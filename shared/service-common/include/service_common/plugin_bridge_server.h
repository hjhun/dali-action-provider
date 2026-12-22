#pragma once

#include <cstddef>
#include <functional>
#include <string>

#include "plugin_common/plugin_abi.h"
#include "plugin_common/plugin_bridge_limits.h"
#include "service_common/bridge_peer_verifier.h"

#ifdef SERVICE_COMMON_WITH_TIZEN
#include <rpc-port.h>
#endif

namespace service_common {

constexpr const char* kDefaultPluginBridgePort = "dali.plugin.bridge";

using plugin_common::kMaxBridgePayloadBytes;

// Package-owned RPC-port server hosted inside <service-application> to serve
// bundled plugin .so requests without relaxing SMACK/DAC isolation.
class PluginBridgeServer {
 public:
  explicit PluginBridgeServer(
      plugin_common::PluginDispatchFn handler,
      std::string port_name = kDefaultPluginBridgePort,
      BridgePeerVerifier verifier = BridgePeerVerifier());
  ~PluginBridgeServer();

  PluginBridgeServer(const PluginBridgeServer&) = delete;
  PluginBridgeServer& operator=(const PluginBridgeServer&) = delete;

  bool Start();
  void Stop();
  bool IsRunning() const { return running_; }
  const std::string& PortName() const { return port_name_; }

  // Transport-independent request steps, called by the rpc-port callback and
  // by unit tests. AuthorizePeer() runs before any payload is read, and
  // AcceptsParcelSize() before the strings are taken out of the parcel.
  // rpc-port has received the parcel as a whole by then: only the client can
  // avoid that, by checking the size before it sends.
  bool AuthorizePeer(const BridgePeer& peer) const;
  static bool AcceptsParcelSize(std::size_t unread_bytes);
  plugin_common::PluginResponse HandlePayload(
      const std::string& action_name, const std::string& arguments_json,
      const std::string& caller_json) const;
  plugin_common::PluginResponse Dispatch(
      const plugin_common::PluginRequest& req) const;

 private:
  plugin_common::PluginDispatchFn handler_;
  std::string port_name_;
  BridgePeerVerifier verifier_;
  bool running_ = false;
#ifdef SERVICE_COMMON_WITH_TIZEN
  rpc_port_stub_h stub_ = nullptr;
#endif
};

}  // namespace service_common
