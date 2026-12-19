#pragma once

#include <functional>
#include <string>

#include "plugin_common/plugin_abi.h"

#ifdef SERVICE_COMMON_WITH_TIZEN
#include <rpc-port.h>
#endif

namespace service_common {

constexpr const char* kDefaultPluginBridgePort = "dali.plugin.bridge";

// Package-owned RPC-port server hosted inside <service-application> to serve
// bundled plugin .so requests without relaxing SMACK/DAC isolation.
class PluginBridgeServer {
 public:
  explicit PluginBridgeServer(plugin_common::PluginDispatchFn handler,
                              std::string port_name = kDefaultPluginBridgePort);
  ~PluginBridgeServer();

  PluginBridgeServer(const PluginBridgeServer&) = delete;
  PluginBridgeServer& operator=(const PluginBridgeServer&) = delete;

  bool Start();
  void Stop();
  bool IsRunning() const { return running_; }
  const std::string& PortName() const { return port_name_; }

  // Exposed for unit testing parcel/request dispatch without Tizen rpc-port.
  plugin_common::PluginResponse Dispatch(
      const plugin_common::PluginRequest& req) const;

 private:
  plugin_common::PluginDispatchFn handler_;
  std::string port_name_;
  bool running_ = false;
#ifdef SERVICE_COMMON_WITH_TIZEN
  rpc_port_stub_h stub_ = nullptr;
#endif
};

}  // namespace service_common
