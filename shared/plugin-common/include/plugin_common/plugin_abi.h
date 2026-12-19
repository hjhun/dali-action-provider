#pragma once

#include <json/json.h>

#include <functional>
#include <string>

#include "action_common/state_store.h"

namespace plugin_common {

struct PluginRequest {
  std::string action_name;
  Json::Value arguments;
  Json::Value caller;
};

struct PluginResponse {
  bool success = false;
  std::string reason;
  Json::Value payload;  // Optional object merged under "result" or root.
  bool wrap_return = true;

  static PluginResponse Ok(Json::Value payload = Json::Value(Json::objectValue),
                           bool wrap_return = true);
  static PluginResponse Error(
      std::string reason,
      Json::Value empty_payload = Json::Value(Json::nullValue),
      bool wrap_return = true);
};

using PluginDispatchFn = std::function<PluginResponse(const PluginRequest&)>;

// Parses MCP JSON-RPC 2.0 request emitted by tizen-action-plugin-launcher.
bool ParsePluginRequest(const char* action_model_json, PluginRequest& out,
                        std::string& error_out);

// Serializes PluginResponse as JSON string compatible with action schemas
// ({"return": {"Success": ..., "Reason": ...}, "result": ...}).
std::string SerializePluginResponse(const PluginResponse& response);

// Safe C ABI entry-point helper: parses JSON, dispatches to handler, catches
// exceptions, allocates *result with strdup() (caller frees with free()).
// Returns 0 on success, -1 on protocol/dispatch failure.
int ExecutePluginAction(const char* action_model_json, char** result,
                        const PluginDispatchFn& handler);

// Opens the shared package SQLite WAL StateStore for a bundled plugin .so.
bool OpenPackageStateStore(action_common::StateStore& store,
                           const std::string& package_id,
                           const std::string& db_filename = "state.db");

}  // namespace plugin_common
