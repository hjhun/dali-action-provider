#include "plugin_common/plugin_abi.h"

namespace {

plugin_common::PluginResponse Handle(const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Control_PowerOff") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Control_PowerOff";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Control_PowerOn") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Control_PowerOn";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {
  return plugin_common::ExecutePluginAction(action_model_json, result, Handle);
}
