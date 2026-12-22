#pragma once

#include <string>

#include "plugin_common/plugin_abi.h"

namespace plugin_common {

constexpr const char* kDefaultPluginBridgePort = "dali.plugin.bridge";
constexpr int kDefaultPluginBridgeTimeoutMs = 5000;

// Invokes a package-owned <service-application> over Tizen rpc-port (Option A
// SMACK-safe IPC bridge). Returns a PluginResponse on success or an error
// response if connection/IPC fails. timeout_ms bounds the wait for the service
// to answer; starting and connecting to the service follow the rpc-port
// default.
PluginResponse InvokeServicePluginBridge(
    const std::string& service_appid, const PluginRequest& req,
    const std::string& port_name = kDefaultPluginBridgePort,
    int timeout_ms = kDefaultPluginBridgeTimeoutMs);

// Waits until fd has a response to read or its peer hung up. The bound applies
// to this request only. Returns false on timeout or error.
bool WaitForResponse(int fd, int timeout_ms);

// Convenience entry-point helper for bundled plugin .so libraries:
// parses action_model_json, forwards to <service_appid>:<port_name> via
// rpc-port, and serializes the response into *result (caller frees).
int ForwardPluginAction(const std::string& service_appid,
                        const char* action_model_json, char** result,
                        const std::string& port_name = kDefaultPluginBridgePort,
                        int timeout_ms = kDefaultPluginBridgeTimeoutMs);

}  // namespace plugin_common
