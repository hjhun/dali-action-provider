#include "plugin_common/plugin_abi.h"

namespace {

plugin_common::PluginResponse Handle(const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_FindStoreApps") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_FindStoreApps";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_Get") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_Get";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_GetForeground") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_GetForeground";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_Install") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_Install";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_Launch") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_Launch";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_LaunchMyContentsUsb") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_LaunchMyContentsUsb";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_LaunchStoreDetail") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_LaunchStoreDetail";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_LaunchStoreSettings") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_LaunchStoreSettings";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_List") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_List";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_ListRunning") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_ListRunning";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.App_Terminate") {
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.App_Terminate";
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
