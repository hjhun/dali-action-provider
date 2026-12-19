#include "plugin/photo_plugin_handler.h"

#include <string>

namespace photo_domain {

plugin_common::PluginResponse HandlePhotoPluginAction(
    PhotoModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices") {
    const auto devices = model.ListPhoneDevices();
    Json::Value root(Json::objectValue);
    root["status"] = devices.empty() ? "no_devices" : "ok";
    Json::Value arr(Json::arrayValue);
    for (const auto& d : devices) {
      Json::Value o(Json::objectValue);
      o["device_name"] = d.device_name;
      o["device_mac"] = d.device_mac;
      o["device_type"] = d.device_type;
      arr.append(std::move(o));
    }
    root["devices"] = std::move(arr);
    if (const auto conn = model.ConnectedPhone()) {
      root["connected_device_name"] = conn->device_name;
      root["connected_device_mac"] = conn->device_mac;
      root["connected_device_mount_path"] = conn->mount_path;
    }
    model.RecordAction("ListPhoneDevices",
                       std::to_string(devices.size()) + " device(s)");
    return plugin_common::PluginResponse::Ok(root, false);
  }

  if (req.action_name == "Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage") {
    const std::string name = req.arguments.get("device_name", "").asString();
    const std::string mac = req.arguments.get("device_mac", "").asString();
    const auto res = model.OpenPhoneStorage(name, mac);
    Json::Value root(Json::objectValue);
    root["status"] = res.status;
    root["device_mac"] = res.device_mac;
    if (!res.mount_path.empty()) {
      root["mount_path"] = res.mount_path;
    }
    root["message"] = res.message;
    return plugin_common::PluginResponse::Ok(root, false);
  }

  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace photo_domain
