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

  if (req.action_name == "Tv_Tizen.Action.Plugin.Settings_Search") {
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

  if (req.action_name == "Tv_Tizen.Action.Plugin.Settings_GetValue") {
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

  if (req.action_name == "Tv_Tizen.Action.Plugin.Settings_SetValue") {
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

  if (req.action_name == "Tv_Tizen.Action.Plugin.Settings_Open") {
    const std::string menu_id = req.arguments.get("menuId", "home").asString();
    domain.SetActivePage(menu_id.empty() ? "home" : menu_id);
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
