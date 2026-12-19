#include "plugin/photo_plugin_handler.h"

namespace photo_domain {

plugin_common::PluginResponse HandlePhotoPluginAction(
    PhotoModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace photo_domain
