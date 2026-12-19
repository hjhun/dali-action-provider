#include "plugin/broadcast_plugin_handler.h"

namespace broadcast_domain {

plugin_common::PluginResponse HandleBroadcastPluginAction(
    BroadcastModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_AddChannelToFavoriteList") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_AddChannelToFavoriteList", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_AddChannelToFavoriteList";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_AddReservation") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_AddReservation", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_AddReservation";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_CancelReservation") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_CancelReservation", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_CancelReservation";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_CheckChannelInFavoriteList") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_CheckChannelInFavoriteList", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_CheckChannelInFavoriteList";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_DeleteChannels") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_DeleteChannels", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_DeleteChannels";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_DeletePvrRecording") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_DeletePvrRecording", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_DeletePvrRecording";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_GetChannelsFromFavoriteList") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_GetChannelsFromFavoriteList", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_GetChannelsFromFavoriteList";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_GetDeletedChannels") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_GetDeletedChannels", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_GetDeletedChannels";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_GetFavoriteLists") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_GetFavoriteLists", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_GetFavoriteLists";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_GetPrograms") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_GetPrograms", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_GetPrograms";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_GetPvrRecordings") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_GetPvrRecordings", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_GetPvrRecordings";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_GetReservations") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_GetReservations", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_GetReservations";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_PlayPvrRecording") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_PlayPvrRecording", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_PlayPvrRecording";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_RemoveChannelFromFavoriteList") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_RemoveChannelFromFavoriteList", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_RemoveChannelFromFavoriteList";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_RestoreAllDeletedChannels") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_RestoreAllDeletedChannels", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_RestoreAllDeletedChannels";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_RestoreDeletedChannels") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_RestoreDeletedChannels", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_RestoreDeletedChannels";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Broadcast_SearchChannels") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Broadcast_SearchChannels", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Broadcast_SearchChannels";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace broadcast_domain
