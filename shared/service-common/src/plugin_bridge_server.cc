#include "service_common/plugin_bridge_server.h"

#include <cstdlib>
#include <exception>
#include <sstream>

#include "action_common/trace_log.h"

#ifdef SERVICE_COMMON_WITH_TIZEN
#include <dlog.h>
#include <rpc-port-internal.h>
#include <rpc-port-parcel.h>
#endif

namespace service_common {
namespace {

#ifdef SERVICE_COMMON_WITH_TIZEN
constexpr const char* kLogTag = "ONEUI_PLUGIN_SRV";

bool ParseJsonObj(const char* raw, Json::Value& out) {
  if (raw == nullptr || raw[0] == '\0') {
    out = Json::Value(Json::objectValue);
    return true;
  }
  Json::CharReaderBuilder builder;
  std::string errs;
  std::istringstream iss(raw);
  if (!Json::parseFromStream(builder, iss, &out, &errs)) {
    return false;
  }
  return true;
}

std::string WriteJsonCompact(const Json::Value& value) {
  if (value.isNull()) {
    return {};
  }
  Json::StreamWriterBuilder writer;
  writer["indentation"] = "";
  return Json::writeString(writer, value);
}

void SendResponseParcel(rpc_port_h port,
                        const plugin_common::PluginResponse& resp) {
  rpc_port_parcel_h out = nullptr;
  if (rpc_port_parcel_create(&out) != RPC_PORT_ERROR_NONE || out == nullptr) {
    return;
  }
  const std::string payload_json = WriteJsonCompact(resp.payload);
  rpc_port_parcel_write_int32(out, resp.success ? 1 : 0);
  rpc_port_parcel_write_int32(out, resp.wrap_return ? 1 : 0);
  rpc_port_parcel_write_string(out, resp.reason.c_str());
  rpc_port_parcel_write_string(out, payload_json.c_str());
  rpc_port_parcel_send(out, port);
  rpc_port_parcel_destroy(out);
}

void OnConnected(const char* sender, const char* /*instance*/,
                 void* /*user_data*/) {
  dlog_print(DLOG_INFO, kLogTag, "Plugin bridge client connected: %s",
             sender ? sender : "(null)");
}

void OnDisconnected(const char* /*sender*/, const char* /*instance*/,
                    void* /*user_data*/) {}

int OnReceived(const char* sender, const char* /*instance*/, rpc_port_h port,
               void* user_data) {
  auto* self = static_cast<PluginBridgeServer*>(user_data);
  if (self == nullptr || port == nullptr) {
    return -1;
  }

  // Only allow trusted system launcher (app_fw=301 / root=0) or same-user
  // package callers. Unknown credentials are rejected, not trusted.
  pid_t peer_pid = -1;
  uid_t peer_uid = static_cast<uid_t>(-1);
  const int peer_ret = rpc_port_get_peer_info(port, &peer_pid, &peer_uid);
  if (!IsTrustedBridgePeer(peer_ret == RPC_PORT_ERROR_NONE, peer_uid,
                           getuid())) {
    const std::string why = peer_ret == RPC_PORT_ERROR_NONE
                                ? "unauthorized_uid=" + std::to_string(peer_uid)
                                : "peer_info_err=" + std::to_string(peer_ret);
    action_common::TraceErr("plugin_ipc_err", "bridge", why);
    dlog_print(DLOG_WARN, kLogTag,
               "Rejected plugin bridge caller %s (sender=%s)", why.c_str(),
               sender ? sender : "(null)");
    SendResponseParcel(port, plugin_common::PluginResponse::Error(
                                 "Unauthorized plugin bridge caller"));
    return -1;
  }

  rpc_port_parcel_h in = nullptr;
  const int rc = rpc_port_parcel_create_from_port(&in, port);
  if (rc != RPC_PORT_ERROR_NONE || in == nullptr) {
    dlog_print(DLOG_ERROR, kLogTag,
               "Failed to read plugin bridge parcel (rc=%d)", rc);
    return -1;
  }

  char* action_raw = nullptr;
  char* args_raw = nullptr;
  char* caller_raw = nullptr;
  const int r1 = rpc_port_parcel_read_string(in, &action_raw);
  const int r2 = rpc_port_parcel_read_string(in, &args_raw);
  const int r3 = rpc_port_parcel_read_string(in, &caller_raw);
  rpc_port_parcel_destroy(in);

  plugin_common::PluginRequest req;
  if (action_raw != nullptr) {
    req.action_name = action_raw;
    std::free(action_raw);
  }
  bool ok = (r1 == RPC_PORT_ERROR_NONE && r2 == RPC_PORT_ERROR_NONE &&
             r3 == RPC_PORT_ERROR_NONE && !req.action_name.empty());
  if (ok) {
    ok = ParseJsonObj(args_raw, req.arguments) &&
         ParseJsonObj(caller_raw, req.caller);
  }
  if (args_raw != nullptr) {
    std::free(args_raw);
  }
  if (caller_raw != nullptr) {
    std::free(caller_raw);
  }

  if (!ok) {
    action_common::TraceErr(
        "plugin_ipc_err", req.action_name.empty() ? "bridge" : req.action_name,
        "invalid_request_parcel");
    SendResponseParcel(port, plugin_common::PluginResponse::Error(
                                 "Invalid plugin bridge request parcel"));
    return 0;
  }

  const plugin_common::PluginResponse resp = self->Dispatch(req);
  if (resp.success) {
    action_common::TraceOk(
        "plugin_ipc_ok", req.action_name,
        std::string("role=server,sender=") + (sender ? sender : "null"));
  } else {
    action_common::TraceWarnErr(
        "action_err", req.action_name,
        resp.reason.empty() ? "handler_error" : resp.reason);
  }
  dlog_print(DLOG_INFO, kLogTag, "Plugin bridge %s -> ok=%d",
             req.action_name.c_str(), resp.success ? 1 : 0);
  SendResponseParcel(port, resp);
  // Single request-response per connection keeps plugin calls stateless and
  // avoids holding idle descriptors across worker threads.
  return 0;
}
#endif

}  // namespace

bool IsTrustedBridgePeer(bool peer_known, unsigned int peer_uid,
                         unsigned int self_uid) {
  if (!peer_known) return false;
  return peer_uid == 0 || peer_uid == 301 || peer_uid == self_uid;
}

PluginBridgeServer::PluginBridgeServer(plugin_common::PluginDispatchFn handler,
                                       std::string port_name)
    : handler_(std::move(handler)), port_name_(std::move(port_name)) {}

PluginBridgeServer::~PluginBridgeServer() { Stop(); }

bool PluginBridgeServer::Start() {
  if (running_) {
    return true;
  }
#ifdef SERVICE_COMMON_WITH_TIZEN
  int rc = rpc_port_stub_create(&stub_, port_name_.c_str());
  if (rc != RPC_PORT_ERROR_NONE || stub_ == nullptr) {
    dlog_print(DLOG_ERROR, kLogTag, "rpc_port_stub_create(%s) failed: %d",
               port_name_.c_str(), rc);
    stub_ = nullptr;
    return false;
  }
  rpc_port_stub_add_connected_event_cb(stub_, OnConnected, this);
  rpc_port_stub_add_disconnected_event_cb(stub_, OnDisconnected, this);
  rpc_port_stub_add_received_event_cb(stub_, OnReceived, this);
  rc = rpc_port_stub_listen(stub_);
  if (rc != RPC_PORT_ERROR_NONE) {
    dlog_print(DLOG_ERROR, kLogTag, "rpc_port_stub_listen(%s) failed: %d",
               port_name_.c_str(), rc);
    rpc_port_stub_destroy(stub_);
    stub_ = nullptr;
    return false;
  }
  running_ = true;
  dlog_print(DLOG_INFO, kLogTag, "Plugin bridge listening on port '%s'",
             port_name_.c_str());
  return true;
#else
  running_ = true;
  return true;
#endif
}

void PluginBridgeServer::Stop() {
  if (!running_) {
    return;
  }
#ifdef SERVICE_COMMON_WITH_TIZEN
  if (stub_ != nullptr) {
    rpc_port_stub_destroy(stub_);
    stub_ = nullptr;
  }
#endif
  running_ = false;
}

plugin_common::PluginResponse PluginBridgeServer::Dispatch(
    const plugin_common::PluginRequest& req) const {
  if (!handler_) {
    return plugin_common::PluginResponse::Error(
        "No plugin bridge handler registered");
  }
  try {
    return handler_(req);
  } catch (const std::exception& e) {
    return plugin_common::PluginResponse::Error(e.what());
  } catch (...) {
    return plugin_common::PluginResponse::Error(
        "Unknown plugin bridge handler exception");
  }
}

}  // namespace service_common
