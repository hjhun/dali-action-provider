#include "plugin_common/plugin_bridge_client.h"

#include <poll.h>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <sstream>

#include "action_common/trace_log.h"
#include "plugin_common/plugin_bridge_limits.h"

#ifdef PLUGIN_COMMON_WITH_TIZEN
#include <dlog.h>
#include <rpc-port-internal.h>
#include <rpc-port-parcel.h>
#include <rpc-port.h>
#endif

namespace plugin_common {
namespace {

std::string WriteJsonCompact(const Json::Value& value) {
  if (value.isNull()) {
    return {};
  }
  Json::StreamWriterBuilder writer;
  writer["indentation"] = "";
  return Json::writeString(writer, value);
}

#ifdef PLUGIN_COMMON_WITH_TIZEN
constexpr const char* kLogTag = "ONEUI_PLUGIN_IPC";

bool ParseJsonValue(const char* raw, Json::Value& out) {
  if (raw == nullptr || raw[0] == '\0') {
    out = Json::Value(Json::nullValue);
    return true;
  }
  Json::CharReaderBuilder builder;
  std::string errs;
  std::istringstream iss(raw);
  return Json::parseFromStream(builder, iss, &out, &errs);
}

struct ProxyGuard {
  rpc_port_proxy_h handle = nullptr;
  ~ProxyGuard() {
    if (handle != nullptr) {
      rpc_port_proxy_destroy(handle);
    }
  }
};

struct ParcelGuard {
  rpc_port_parcel_h handle = nullptr;
  ~ParcelGuard() {
    if (handle != nullptr) {
      rpc_port_parcel_destroy(handle);
    }
  }
};
#endif

}  // namespace

PluginResponse InvokeServicePluginBridge(const std::string& service_appid,
                                         const PluginRequest& req,
                                         const std::string& port_name,
                                         int timeout_ms) {
  if (service_appid.empty()) {
    action_common::TraceErr("plugin_ipc_err", req.action_name,
                            "empty_service_appid");
    return PluginResponse::Error("Empty service_appid for plugin IPC bridge");
  }
  // The service refuses a larger request, too, but only after it was started
  // and has received all of it.
  const std::string args_json = WriteJsonCompact(req.arguments);
  const std::string caller_json = WriteJsonCompact(req.caller);
  const std::size_t size =
      BridgePayloadSize(req.action_name, args_json, caller_json);
  if (size > kMaxBridgePayloadBytes) {
    action_common::TraceErr("plugin_ipc_err", req.action_name,
                            "payload_too_large=" + std::to_string(size));
    return PluginResponse::Error("Plugin bridge request too large");
  }
#ifdef PLUGIN_COMMON_WITH_TIZEN
  ProxyGuard proxy;
  int rc = rpc_port_proxy_create(&proxy.handle);
  if (rc != RPC_PORT_ERROR_NONE || proxy.handle == nullptr) {
    dlog_print(DLOG_ERROR, kLogTag, "rpc_port_proxy_create failed: %d", rc);
    return PluginResponse::Error("Failed to create RPC proxy: " +
                                 std::to_string(rc));
  }

  // Internal API: the public one cannot ask to start the service in the
  // background, which the service's allow-background-launch relies on.
  rpc_port_proxy_action_set_allow_bg(proxy.handle, true);

  rc = rpc_port_proxy_connect_sync(proxy.handle, service_appid.c_str(),
                                   port_name.c_str());
  if (rc != RPC_PORT_ERROR_NONE) {
    action_common::TraceErr("plugin_ipc_err", req.action_name,
                            "connect_failed_rc=" + std::to_string(rc));
    dlog_print(DLOG_ERROR, kLogTag,
               "rpc_port_proxy_connect_sync(%s:%s) failed: %d",
               service_appid.c_str(), port_name.c_str(), rc);
    return PluginResponse::Error("Failed to connect to " + service_appid + ":" +
                                 port_name + " (rc=" + std::to_string(rc) +
                                 ")");
  }

  rpc_port_h port = nullptr;
  rc = rpc_port_proxy_get_port(proxy.handle, RPC_PORT_PORT_MAIN, &port);
  if (rc != RPC_PORT_ERROR_NONE || port == nullptr) {
    return PluginResponse::Error(
        "Failed to get RPC main port (rc=" + std::to_string(rc) + ")");
  }

  ParcelGuard req_parcel;
  rc = rpc_port_parcel_create(&req_parcel.handle);
  if (rc != RPC_PORT_ERROR_NONE || req_parcel.handle == nullptr) {
    return PluginResponse::Error("Failed to create request parcel");
  }

  if (rpc_port_parcel_write_string(
          req_parcel.handle, req.action_name.c_str()) != RPC_PORT_ERROR_NONE ||
      rpc_port_parcel_write_string(req_parcel.handle, args_json.c_str()) !=
          RPC_PORT_ERROR_NONE ||
      rpc_port_parcel_write_string(req_parcel.handle, caller_json.c_str()) !=
          RPC_PORT_ERROR_NONE) {
    return PluginResponse::Error("Failed to serialize request parcel");
  }

  rc = rpc_port_parcel_send(req_parcel.handle, port);
  if (rc != RPC_PORT_ERROR_NONE) {
    rpc_port_disconnect(port);
    return PluginResponse::Error(
        "Failed to send RPC request parcel (rc=" + std::to_string(rc) + ")");
  }

  // rpc_port_set_timeout() would change every rpc-port user of the shared
  // plugin launcher process, so only this wait is bounded by timeout_ms.
  if (timeout_ms > 0) {
    int fd = -1;
    rc = rpc_port_get_read_fd(port, &fd);
    if (rc != RPC_PORT_ERROR_NONE || !WaitForResponse(fd, timeout_ms)) {
      rpc_port_disconnect(port);
      action_common::TraceErr(
          "plugin_ipc_err", req.action_name,
          "response_timeout_ms=" + std::to_string(timeout_ms) +
              ",rc=" + std::to_string(rc));
      return PluginResponse::Error("Timed out waiting for " + service_appid);
    }
  }

  ParcelGuard resp_parcel;
  rc = rpc_port_parcel_create_from_port(&resp_parcel.handle, port);
  rpc_port_disconnect(port);
  if (rc != RPC_PORT_ERROR_NONE || resp_parcel.handle == nullptr) {
    return PluginResponse::Error("Failed to receive RPC response parcel (rc=" +
                                 std::to_string(rc) + ")");
  }

  int success_i = 0;
  int wrap_return_i = 1;
  char* reason_raw = nullptr;
  char* payload_raw = nullptr;
  const int r1 = rpc_port_parcel_read_int32(resp_parcel.handle, &success_i);
  const int r2 = rpc_port_parcel_read_int32(resp_parcel.handle, &wrap_return_i);
  const int r3 = rpc_port_parcel_read_string(resp_parcel.handle, &reason_raw);
  const int r4 = rpc_port_parcel_read_string(resp_parcel.handle, &payload_raw);

  PluginResponse resp;
  resp.success = (success_i != 0);
  resp.wrap_return = (wrap_return_i != 0);
  if (reason_raw != nullptr) {
    resp.reason = reason_raw;
    std::free(reason_raw);
  }
  if (r1 != RPC_PORT_ERROR_NONE || r2 != RPC_PORT_ERROR_NONE ||
      r3 != RPC_PORT_ERROR_NONE || r4 != RPC_PORT_ERROR_NONE) {
    if (payload_raw != nullptr) {
      std::free(payload_raw);
    }
    return PluginResponse::Error("Malformed RPC response parcel");
  }
  if (payload_raw != nullptr) {
    if (!ParseJsonValue(payload_raw, resp.payload)) {
      std::free(payload_raw);
      action_common::TraceErr("plugin_ipc_err", req.action_name,
                              "invalid_json_payload");
      return PluginResponse::Error("Invalid JSON payload in RPC response");
    }
    std::free(payload_raw);
  }
  action_common::TraceOk(
      "plugin_ipc_ok", req.action_name,
      "svc=" + service_appid + ",ok=" + (resp.success ? "1" : "0"));
  return resp;
#else
  (void)port_name;
  (void)timeout_ms;
  return PluginResponse::Error("Plugin IPC bridge unavailable in host build");
#endif
}

bool WaitForResponse(int fd, int timeout_ms) {
  using Clock = std::chrono::steady_clock;
  if (fd < 0) return false;
  const auto deadline = Clock::now() + std::chrono::milliseconds(timeout_ms);
  struct pollfd pfd{fd, POLLIN, 0};
  for (;;) {
    const auto left =
        std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
    const int ready =
        poll(&pfd, 1, static_cast<int>(std::max<int64_t>(left.count(), 0)));
    if (ready < 0 && errno == EINTR) continue;
    return ready > 0 && (pfd.revents & (POLLIN | POLLHUP)) != 0;
  }
}

int ForwardPluginAction(const std::string& service_appid,
                        const char* action_model_json, char** result,
                        const std::string& port_name, int timeout_ms) {
  return ExecutePluginAction(action_model_json, result,
                             [&](const PluginRequest& req) {
                               return InvokeServicePluginBridge(
                                   service_appid, req, port_name, timeout_ms);
                             });
}

}  // namespace plugin_common
