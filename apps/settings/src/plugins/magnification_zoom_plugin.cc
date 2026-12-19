#include "plugin_common/plugin_abi.h"
#include "settings_store.h"

namespace {
constexpr const char* kPkgId = "org.tizen.dali.settings";

plugin_common::PluginResponse Handle(const plugin_common::PluginRequest& req) {
  if (req.action_name !=
      "Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom") {
    return plugin_common::PluginResponse::Error("Unsupported action: " +
                                                req.action_name);
  }
  action_common::StateStore raw;
  if (!plugin_common::OpenPackageStateStore(raw, kPkgId)) {
    return plugin_common::PluginResponse::Error(
        "Failed to open shared Settings StateStore");
  }
  settings_domain::SettingsDomainStore domain(raw);
  domain.EnsureSeeded();

  Json::Value root(Json::objectValue);
  Json::Value ret(Json::objectValue);
  ret["Success"] = true;
  ret["Reason"] = "";
  root["return"] = std::move(ret);
  root["CurrentZoomLevel"] = domain.GetMagnificationZoom();
  root["Enabled"] = domain.IsMagnificationEnabled();
  return plugin_common::PluginResponse::Ok(root, false);
}

}  // namespace

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {
  return plugin_common::ExecutePluginAction(action_model_json, result, Handle);
}
