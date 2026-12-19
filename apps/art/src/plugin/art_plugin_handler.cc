#include "plugin/art_plugin_handler.h"

namespace art_domain {

plugin_common::PluginResponse HandleArtPluginAction(
    ArtModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Art_Search") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Art_Search", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Art_Search";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace art_domain
