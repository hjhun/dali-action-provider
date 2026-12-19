#include "plugin/settings_plugin_handler.h"

#include <string>

namespace settings_domain {
namespace {

Json::Value SpeakerToJson(const BtDevice& d) {
  Json::Value obj(Json::objectValue);
  obj["Address"] = d.address;
  obj["Name"] = d.name;
  obj["Connected"] = d.connected;
  obj["LastConnected"] = d.last_connected;
  obj["Kind"] = d.kind;
  return obj;
}

Json::Value ConnectedSpeakersJson(const SettingsDomainStore& domain) {
  Json::Value arr(Json::arrayValue);
  for (const auto& sp : domain.GetConnectedSpeakers()) {
    arr.append(SpeakerToJson(sp));
  }
  return arr;
}

}  // namespace

plugin_common::PluginResponse HandleSettingsPluginAction(
    SettingsDomainStore& domain, const plugin_common::PluginRequest& req) {
  const auto& name = req.action_name;

  // --- Generic Settings plugin actions ---
  if (name == "Tv_Tizen.Action.Plugin.Settings_Search") {
    const std::string query = req.arguments.get("query", "").asString();
    const auto items = domain.SearchItems(query);
    Json::Value arr(Json::arrayValue);
    for (const auto& it : items) {
      Json::Value obj(Json::objectValue);
      obj["menu_id"] = it.menu_id;
      obj["display_name"] = it.display_name;
      obj["description"] = "EnableStatus: Enabled; Category: " + it.category +
                           "; HelpText: " + it.help_text +
                           "; Value: " + it.value + " (" + it.value_name + ")";
      arr.append(std::move(obj));
    }
    plugin_common::PluginResponse resp;
    resp.success = true;
    resp.reason = std::to_string(items.size()) + " match(es); language: en_US";
    resp.payload = std::move(arr);
    resp.wrap_return = true;
    return resp;
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_GetValue") {
    const std::string menu_id = req.arguments.get("menuId", "").asString();
    const auto item = domain.GetItem(menu_id);
    Json::Value out(Json::objectValue);
    if (!item.has_value()) {
      out["value"] = "";
      out["valueName"] = "";
      return plugin_common::PluginResponse::Error(
          "Setting item not found: " + menu_id, out);
    }
    out["value"] = item->value;
    out["valueName"] = item->value_name;
    return plugin_common::PluginResponse::Ok(out);
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_SetValue") {
    const std::string menu_id = req.arguments.get("menuId", "").asString();
    const std::string value = req.arguments.get("value", "").asString();
    const auto r = domain.SetItemValue(menu_id, value);
    if (!r.success) {
      return plugin_common::PluginResponse::Error(r.reason);
    }
    const auto updated = domain.GetItem(menu_id);
    Json::Value out(Json::objectValue);
    out["value"] = updated ? updated->value : value;
    out["valueName"] = updated ? updated->value_name : value;
    return plugin_common::PluginResponse::Ok(out);
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_Open") {
    const std::string menu_id = req.arguments.get("menuId", "home").asString();
    domain.SetActivePage(menu_id.empty() ? "home" : menu_id);
    return plugin_common::PluginResponse::Ok(Json::Value(Json::nullValue));
  }

  // --- Bluetooth speaker plugin actions ---
  if (name == "Tv_Tizen.Action.Plugin.Settings_GetPairedBluetoothSpeakers") {
    Json::Value arr(Json::arrayValue);
    for (const auto& sp : domain.GetPairedDevices(true)) {
      arr.append(SpeakerToJson(sp));
    }
    return plugin_common::PluginResponse::Ok(arr);
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_ConnectBluetoothSpeaker") {
    const std::string mode = req.arguments.get("Mode", "multi").asString();
    OpResult r;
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

  if (name == "Tv_Tizen.Action.Plugin.Settings_DisconnectBluetoothSpeaker") {
    std::string addr;
    if (req.arguments.isMember("speaker") &&
        req.arguments["speaker"].isObject()) {
      addr = req.arguments["speaker"].get("Address", "").asString();
    }
    const auto r = domain.DisconnectDevice(addr);
    if (!r.success) {
      return plugin_common::PluginResponse::Error(r.reason);
    }
    Json::Value res(Json::objectValue);
    res["SoundOutput"] = domain.ActiveSoundOutput();
    return plugin_common::PluginResponse::Ok(res);
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_OpenBluetoothSpeakerList") {
    domain.SetActivePage("bluetooth_speakers");
    return plugin_common::PluginResponse::Ok(Json::Value(Json::nullValue));
  }

  // --- Network / Wi-Fi / Q-Symphony speaker plugin actions ---
  if (name == "Tv_Tizen.Action.Plugin.Settings_ConnectWifiSpeaker") {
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

  if (name == "Tv_Tizen.Action.Plugin.Settings_DisconnectWifiSpeaker") {
    std::string output;
    const auto r = domain.DisconnectWifiSpeaker(output);
    Json::Value res(Json::objectValue);
    res["SoundOutput"] = output;
    return r.success ? plugin_common::PluginResponse::Ok(res)
                     : plugin_common::PluginResponse::Error(r.reason);
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_ConnectQSymphony") {
    const auto r = domain.ConnectQSymphony();
    return r.success
               ? plugin_common::PluginResponse::Ok(Json::Value(Json::nullValue))
               : plugin_common::PluginResponse::Error(r.reason);
  }

  if (name == "Tv_Tizen.Action.Plugin.Settings_DisconnectQSymphony") {
    std::string output;
    const auto r = domain.DisconnectQSymphony(output);
    Json::Value res(Json::objectValue);
    res["SoundOutput"] = output;
    return r.success ? plugin_common::PluginResponse::Ok(res)
                     : plugin_common::PluginResponse::Error(r.reason);
  }

  // --- Magnification zoom plugin action ---
  if (name == "Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom") {
    Json::Value root(Json::objectValue);
    Json::Value ret(Json::objectValue);
    ret["Success"] = true;
    ret["Reason"] = "";
    root["return"] = std::move(ret);
    root["CurrentZoomLevel"] = std::to_string(domain.GetMagnificationZoom());
    root["Enabled"] = domain.IsMagnificationEnabled();
    return plugin_common::PluginResponse::Ok(root, false);
  }

  return plugin_common::PluginResponse::Error("Unsupported action: " + name);
}

}  // namespace settings_domain
