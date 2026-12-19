#include <string>

#include "plugin_common/plugin_abi.h"
#include "settings_store.h"

namespace {
constexpr const char* kPkgId = "org.tizen.dali.settings";

plugin_common::PluginResponse Handle(const plugin_common::PluginRequest& req) {
  action_common::StateStore raw;
  if (!plugin_common::OpenPackageStateStore(raw, kPkgId)) {
    return plugin_common::PluginResponse::Error(
        "Failed to open shared Settings StateStore");
  }
  settings_domain::SettingsDomainStore domain(raw);
  domain.EnsureSeeded();

  if (req.action_name == "Tv_Tizen.Action.Plugin.Settings_ConnectWifiSpeaker") {
    if (!req.arguments.isMember("SpeakerID") ||
        !req.arguments["SpeakerID"].isInt()) {
      return plugin_common::PluginResponse::Error("Missing integer SpeakerID");
    }
    std::string output;
    const auto r =
        domain.ConnectWifiSpeaker(req.arguments["SpeakerID"].asInt(), output);
    if (!r.success) {
      return plugin_common::PluginResponse::Error(r.reason);
    }
    Json::Value res(Json::objectValue);
    res["SoundOutput"] = output;
    return plugin_common::PluginResponse::Ok(res);
  }

  if (req.action_name ==
      "Tv_Tizen.Action.Plugin.Settings_DisconnectWifiSpeaker") {
    std::string output;
    const auto r = domain.DisconnectWifiSpeaker(output);
    Json::Value res(Json::objectValue);
    res["SoundOutput"] = output;
    return r.success ? plugin_common::PluginResponse::Ok(res)
                     : plugin_common::PluginResponse::Error(r.reason);
  }

  if (req.action_name == "Tv_Tizen.Action.Plugin.Settings_ConnectQSymphony") {
    const auto r = domain.ConnectQSymphony();
    return r.success
               ? plugin_common::PluginResponse::Ok(Json::Value(Json::nullValue))
               : plugin_common::PluginResponse::Error(r.reason);
  }

  if (req.action_name ==
      "Tv_Tizen.Action.Plugin.Settings_DisconnectQSymphony") {
    std::string output;
    const auto r = domain.DisconnectQSymphony(output);
    Json::Value res(Json::objectValue);
    res["SoundOutput"] = output;
    return r.success ? plugin_common::PluginResponse::Ok(res)
                     : plugin_common::PluginResponse::Error(r.reason);
  }

  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {
  return plugin_common::ExecutePluginAction(action_model_json, result, Handle);
}
