#include "plugin/video_plugin_handler.h"

namespace video_domain {

plugin_common::PluginResponse HandleVideoPluginAction(
    VideoModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Content_Find") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Content_Find", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Content_Find";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Content_ListPrograms") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Content_ListPrograms", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Content_ListPrograms";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Content_Play") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Content_Play", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Content_Play";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Media_PlayVideo") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Media_PlayVideo", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Media_PlayVideo";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace video_domain
