#include <string>

#include "plugin_common/plugin_abi.h"
#include "settings_store.h"

namespace {
constexpr const char* kPkgId = "org.tizen.dali.settings";

Json::Value SpeakerToJson(const settings_domain::BtDevice& d) {
  Json::Value obj(Json::objectValue);
  obj["Address"] = d.address;
  obj["Name"] = d.name;
  obj["Connected"] = d.connected;
  obj["LastConnected"] = d.last_connected;
  obj["Kind"] = d.kind;
  return obj;
}

Json::Value ConnectedSpeakersJson(
    const settings_domain::SettingsDomainStore& domain) {
  Json::Value arr(Json::arrayValue);
  for (const auto& sp : domain.GetConnectedSpeakers()) {
    arr.append(SpeakerToJson(sp));
  }
  return arr;
}

plugin_common::PluginResponse Handle(const plugin_common::PluginRequest& req) {
  action_common::StateStore raw;
  if (!plugin_common::OpenPackageStateStore(raw, kPkgId)) {
    return plugin_common::PluginResponse::Error(
        "Failed to open shared Settings StateStore");
  }
  settings_domain::SettingsDomainStore domain(raw);
  domain.EnsureSeeded();

  if (req.action_name ==
      "Tv_Tizen.Action.Plugin.Settings_GetPairedBluetoothSpeakers") {
    Json::Value arr(Json::arrayValue);
    for (const auto& sp : domain.GetPairedDevices(true)) {
      arr.append(SpeakerToJson(sp));
    }
    return plugin_common::PluginResponse::Ok(arr);
  }

  if (req.action_name ==
      "Tv_Tizen.Action.Plugin.Settings_ConnectBluetoothSpeaker") {
    const std::string mode = req.arguments.get("Mode", "multi").asString();
    settings_domain::OpResult r;
    if (req.arguments.isMember("speaker") &&
        req.arguments["speaker"].isObject()) {
      const std::string addr =
          req.arguments["speaker"].get("Address", "").asString();
      r = domain.ConnectDevice(addr, mode);
    } else {
      r = domain.ConnectLastSpeakers();
    }
    Json::Value connected = ConnectedSpeakersJson(domain);
    return r.success
               ? plugin_common::PluginResponse::Ok(connected)
               : plugin_common::PluginResponse::Error(r.reason, connected);
  }

  if (req.action_name ==
      "Tv_Tizen.Action.Plugin.Settings_DisconnectBluetoothSpeaker") {
    std::string addr;
    if (req.arguments.isMember("speaker") &&
        req.arguments["speaker"].isObject()) {
      addr = req.arguments["speaker"].get("Address", "").asString();
    }
    const auto r = domain.DisconnectDevice(addr);
    Json::Value connected = ConnectedSpeakersJson(domain);
    return r.success
               ? plugin_common::PluginResponse::Ok(connected)
               : plugin_common::PluginResponse::Error(r.reason, connected);
  }

  if (req.action_name ==
      "Tv_Tizen.Action.Plugin.Settings_OpenBluetoothSpeakerList") {
    domain.SetActivePage("bluetooth_speakers");
    return plugin_common::PluginResponse::Ok(Json::Value(Json::nullValue));
  }

  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {
  return plugin_common::ExecutePluginAction(action_model_json, result, Handle);
}
