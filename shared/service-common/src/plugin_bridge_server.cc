#include "service_common/plugin_bridge_server.h"

#include <cstdlib>
#include <exception>
#include <memory>
#include <sstream>
#include <utility>

#include "action_common/trace_log.h"

#ifdef SERVICE_COMMON_WITH_TIZEN
#include <dlog.h>
#include <rpc-port-internal.h>
#include <rpc-port-parcel-internal.h>
#include <rpc-port-parcel.h>
#endif

namespace service_common {
namespace {

constexpr const char* kTooLarge = "Plugin bridge request too large";

bool ParseJsonObj(const std::string& raw, Json::Value& out) {
  if (raw.empty()) {
    out = Json::Value(Json::objectValue);
    return true;
  }
  Json::CharReaderBuilder builder;
  std::string errs;
  std::istringstream iss(raw);
  try {
    return Json::parseFromStream(builder, iss, &out, &errs);
  } catch (const Json::Exception&) {
    // jsoncpp throws when the nesting exceeds its stack limit.
    return false;
  }
}

#ifdef SERVICE_COMMON_WITH_TIZEN
constexpr const char* kLogTag = "ONEUI_PLUGIN_SRV";

// rpc-port refuses the connection of any app (uid >= 5000) without this
// platform-level privilege. It does not check system daemons such as the
// plugin launcher, so BridgePeerVerifier still decides about every caller.
constexpr const char* kBridgePrivilege =
    "http://tizen.org/privilege/internal/default/platform";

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

BridgePeer QueryPeer(rpc_port_h port) {
  BridgePeer peer;
  const int ret = rpc_port_get_peer_info(port, &peer.pid, &peer.uid);
  if (ret != RPC_PORT_ERROR_NONE) {
    dlog_print(DLOG_ERROR, kLogTag, "rpc_port_get_peer_info() failed: %d", ret);
    return peer;
  }
  const int fd_ret = rpc_port_get_read_fd(port, &peer.socket_fd);
  if (fd_ret != RPC_PORT_ERROR_NONE) {
    dlog_print(DLOG_ERROR, kLogTag, "rpc_port_get_read_fd() failed: %d",
               fd_ret);
    return peer;
  }
  peer.known = true;
  return peer;
}

// The part of a parcel that has not been read, without its header.
bool ReadUnreadSize(rpc_port_parcel_h parcel, std::size_t* size) {
  unsigned int end = 0;
  unsigned int position = 0;
  int ret = rpc_port_parcel_get_data_size(parcel, &end);
  if (ret == RPC_PORT_ERROR_NONE) {
    ret = rpc_port_parcel_get_reader(parcel, &position);
  }
  if (ret != RPC_PORT_ERROR_NONE || position > end) {
    dlog_print(DLOG_ERROR, kLogTag, "Failed to get the parcel size: %d", ret);
    return false;
  }
  *size = end - position;
  return true;
}

// Takes ownership of a string read from a parcel.
std::string TakeParcelString(rpc_port_parcel_h parcel, bool* ok) {
  char* raw = nullptr;
  const int ret = rpc_port_parcel_read_string(parcel, &raw);
  std::unique_ptr<char, decltype(&std::free)> owned(raw, std::free);
  if (ret != RPC_PORT_ERROR_NONE) *ok = false;
  return owned ? std::string(owned.get()) : std::string();
}

int OnReceived(const char* sender, const char* /*instance*/, rpc_port_h port,
               void* user_data) {
  auto* self = static_cast<PluginBridgeServer*>(user_data);
  if (self == nullptr || port == nullptr) {
    return -1;
  }

  // Unauthorized callers are rejected before any of their payload is read.
  if (!self->AuthorizePeer(QueryPeer(port))) {
    dlog_print(DLOG_WARN, kLogTag, "Rejected plugin bridge caller (sender=%s)",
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

  std::size_t unread = 0;
  bool ok = ReadUnreadSize(in, &unread);
  if (ok && !PluginBridgeServer::AcceptsParcelSize(unread)) {
    rpc_port_parcel_destroy(in);
    SendResponseParcel(port, plugin_common::PluginResponse::Error(kTooLarge));
    return 0;
  }
  std::string action_name;
  std::string arguments_json;
  std::string caller_json;
  if (ok) {
    action_name = TakeParcelString(in, &ok);
    arguments_json = TakeParcelString(in, &ok);
    caller_json = TakeParcelString(in, &ok);
  }
  rpc_port_parcel_destroy(in);
  if (!ok) {
    action_common::TraceErr("plugin_ipc_err", "bridge",
                            "invalid_request_parcel");
    SendResponseParcel(port, plugin_common::PluginResponse::Error(
                                 "Invalid plugin bridge request parcel"));
    return 0;
  }

  const plugin_common::PluginResponse resp =
      self->HandlePayload(action_name, arguments_json, caller_json);
  dlog_print(DLOG_INFO, kLogTag, "Plugin bridge %s -> ok=%d",
             action_common::SanitizeTraceValue(action_name).c_str(),
             resp.success ? 1 : 0);
  SendResponseParcel(port, resp);
  // Single request-response per connection keeps plugin calls stateless and
  // avoids holding idle descriptors across worker threads.
  return 0;
}
#endif

}  // namespace

PluginBridgeServer::PluginBridgeServer(plugin_common::PluginDispatchFn handler,
                                       std::string port_name,
                                       BridgePeerVerifier verifier)
    : handler_(std::move(handler)),
      port_name_(std::move(port_name)),
      verifier_(std::move(verifier)) {}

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
  rc = rpc_port_stub_add_privilege(stub_, kBridgePrivilege);
  if (rc != RPC_PORT_ERROR_NONE) {
    dlog_print(DLOG_ERROR, kLogTag,
               "rpc_port_stub_add_privilege(%s) failed: %d", port_name_.c_str(),
               rc);
    rpc_port_stub_destroy(stub_);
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

bool PluginBridgeServer::AuthorizePeer(const BridgePeer& peer) const {
  std::string reason;
  if (verifier_.IsTrusted(peer, &reason)) return true;
  action_common::TraceErr("plugin_ipc_err", "bridge", reason);
  return false;
}

bool PluginBridgeServer::AcceptsParcelSize(std::size_t unread_bytes) {
  if (unread_bytes <= plugin_common::kMaxBridgeParcelBytes) return true;
  action_common::TraceErr("plugin_ipc_err", "bridge",
                          "parcel_too_large=" + std::to_string(unread_bytes));
  return false;
}

plugin_common::PluginResponse PluginBridgeServer::HandlePayload(
    const std::string& action_name, const std::string& arguments_json,
    const std::string& caller_json) const {
  const std::size_t size = plugin_common::BridgePayloadSize(
      action_name, arguments_json, caller_json);
  if (size > kMaxBridgePayloadBytes) {
    action_common::TraceErr("plugin_ipc_err", "bridge",
                            "payload_too_large=" + std::to_string(size));
    return plugin_common::PluginResponse::Error(kTooLarge);
  }

  plugin_common::PluginRequest req;
  req.action_name = action_name;
  if (action_name.empty() || !ParseJsonObj(arguments_json, req.arguments) ||
      !ParseJsonObj(caller_json, req.caller)) {
    action_common::TraceErr("plugin_ipc_err",
                            action_name.empty() ? "bridge" : action_name,
                            "invalid_request_parcel");
    return plugin_common::PluginResponse::Error(
        "Invalid plugin bridge request parcel");
  }

  plugin_common::PluginResponse resp = Dispatch(req);
  if (resp.success) {
    action_common::TraceOk("plugin_ipc_ok", action_name, "role=server");
  } else {
    action_common::TraceWarnErr(
        "action_err", action_name,
        resp.reason.empty() ? "handler_error" : resp.reason);
  }
  return resp;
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
