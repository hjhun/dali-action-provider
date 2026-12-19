#include "plugin/system_plugin_handler.h"

namespace system_domain {

plugin_common::PluginResponse HandleSystemPluginAction(
    SystemModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_LowerBtSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_LowerBtSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_LowerBtSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_LowerWifiSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_LowerWifiSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_LowerWifiSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_MuteBtSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_MuteBtSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_MuteBtSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_MuteWifiSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_MuteWifiSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_MuteWifiSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_RaiseBtSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_RaiseBtSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_RaiseBtSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_RaiseWifiSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_RaiseWifiSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_RaiseWifiSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_SetWifiSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_SetWifiSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_SetWifiSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_UnmuteBtSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_UnmuteBtSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_UnmuteBtSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.System_UnmuteWifiSpeakerVolume") {
    model.RecordAction("Tv_Tizen.Action.Plugin.System_UnmuteWifiSpeakerVolume", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.System_UnmuteWifiSpeakerVolume";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace system_domain
