#include "plugin/context_plugin_handler.h"

namespace context_domain {

plugin_common::PluginResponse HandleContextPluginAction(
    ContextModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Context_GetCatalog") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Context_GetCatalog", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Context_GetCatalog";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Context_GetContext") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Context_GetContext", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Context_GetContext";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Context_GetContextByCount") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Context_GetContextByCount", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Context_GetContextByCount";
    return plugin_common::PluginResponse::Ok(payload);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Context_GetContextByTimestamp") {
    model.RecordAction("Tv_Tizen.Action.Plugin.Context_GetContextByTimestamp", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "Tv_Tizen.Action.Plugin.Context_GetContextByTimestamp";
    return plugin_common::PluginResponse::Ok(payload);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace context_domain
