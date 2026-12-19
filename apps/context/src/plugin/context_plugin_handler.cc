#include "plugin/context_plugin_handler.h"

#include <map>
#include <string>
#include <vector>

namespace context_domain {
namespace {

plugin_common::PluginResponse ErrorJson(const std::string& code,
                                        const std::string& msg) {
  Json::Value root(Json::objectValue);
  root["status"] = "error";
  Json::Value err(Json::objectValue);
  err["code"] = code;
  err["message"] = msg;
  root["error"] = std::move(err);
  return plugin_common::PluginResponse::Ok(root, false);
}

plugin_common::PluginResponse SuccessData(Json::Value data) {
  Json::Value root(Json::objectValue);
  root["status"] = "success";
  root["data"] = std::move(data);
  return plugin_common::PluginResponse::Ok(root, false);
}

Json::Value RecordToJson(const ContextRecord& r) {
  Json::Value o(Json::objectValue);
  o["plugin"] = r.plugin;
  o["key"] = r.data_key;
  o["timestamp"] = r.timestamp;
  o["value"] = r.data_value;
  o["puid"] = r.puid;
  o["pii_level"] = r.pii_level;
  return o;
}

}  // namespace

plugin_common::PluginResponse HandleContextPluginAction(
    ContextModel& model, const plugin_common::PluginRequest& req) {
  const std::string& n = req.action_name;
  const auto& args = req.arguments;

  if (n == "Tv_Tizen.Action.Plugin.Context_GetCatalog") {
    std::vector<std::string> filter;
    if (args.isMember("plugins") && args["plugins"].isArray()) {
      for (const auto& item : args["plugins"]) {
        if (item.isString()) filter.push_back(item.asString());
      }
    }
    const auto entries = model.GetCatalog(filter);
    Json::Value items(Json::arrayValue);
    if (filter.empty()) {
      std::map<std::string, std::vector<std::string>> grouped;
      for (const auto& e : entries) {
        grouped[e.plugin].push_back(e.data_key);
      }
      for (const auto& [plugin, keys] : grouped) {
        Json::Value row(Json::objectValue);
        row["plugin"] = plugin;
        row["key_count"] = static_cast<int>(keys.size());
        Json::Value karr(Json::arrayValue);
        for (const auto& k : keys) karr.append(k);
        row["keys"] = std::move(karr);
        items.append(std::move(row));
      }
    } else {
      for (const auto& e : entries) {
        Json::Value row(Json::objectValue);
        row["plugin"] = e.plugin;
        row["key"] = e.data_key;
        row["type"] = e.type;
        row["scope"] = e.scope;
        row["share_mode"] = e.share_mode;
        row["description"] = e.description;
        row["sensitive"] = e.sensitive;
        row["pii_level"] = e.pii_level;
        items.append(std::move(row));
      }
    }
    Json::Value data(Json::objectValue);
    data["items"] = std::move(items);
    model.RecordAction("Plugin.Context_GetCatalog",
                       std::to_string(entries.size()));
    return SuccessData(std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.Context_GetContext") {
    const std::string plugin =
        args.isMember("plugin") && args["plugin"].isString()
            ? args["plugin"].asString()
            : "";
    const std::string key = args.isMember("key") && args["key"].isString()
                                ? args["key"].asString()
                                : "";
    if (plugin.empty() || key.empty()) {
      return ErrorJson("invalid_argument",
                       "plugin and key are required strings");
    }
    const std::string puid = args.isMember("puid") && args["puid"].isString()
                                 ? args["puid"].asString()
                                 : "";
    const auto recs = model.GetPluginContext(plugin, key, puid, 1, "", "");
    if (recs.empty()) {
      return ErrorJson("not_found",
                       "No context record for " + plugin + "/" + key);
    }
    model.RecordAction("Plugin.Context_GetContext", plugin + "/" + key);
    return SuccessData(RecordToJson(recs.front()));
  }

  if (n == "Tv_Tizen.Action.Plugin.Context_GetContextByCount") {
    const std::string plugin =
        args.isMember("plugin") && args["plugin"].isString()
            ? args["plugin"].asString()
            : "";
    const std::string key = args.isMember("key") && args["key"].isString()
                                ? args["key"].asString()
                                : "";
    if (plugin.empty() || key.empty() || !args.isMember("count") ||
        !args["count"].isInt() || args["count"].asInt() <= 0) {
      return ErrorJson("invalid_argument",
                       "plugin, key, and positive integer count are required");
    }
    const int count = args["count"].asInt();
    const std::string puid = args.isMember("puid") && args["puid"].isString()
                                 ? args["puid"].asString()
                                 : "";
    const auto recs = model.GetPluginContext(plugin, key, puid, count, "", "");
    Json::Value items(Json::arrayValue);
    for (const auto& r : recs) items.append(RecordToJson(r));
    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(recs.size());
    data["items"] = std::move(items);
    model.RecordAction("Plugin.Context_GetContextByCount",
                       std::to_string(recs.size()));
    return SuccessData(std::move(data));
  }

  if (n == "Tv_Tizen.Action.Plugin.Context_GetContextByTimestamp") {
    const std::string plugin =
        args.isMember("plugin") && args["plugin"].isString()
            ? args["plugin"].asString()
            : "";
    const std::string key = args.isMember("key") && args["key"].isString()
                                ? args["key"].asString()
                                : "";
    const std::string start_t =
        args.isMember("start_time") && args["start_time"].isString()
            ? args["start_time"].asString()
            : "";
    const std::string end_t =
        args.isMember("end_time") && args["end_time"].isString()
            ? args["end_time"].asString()
            : "";
    if (plugin.empty() || key.empty() || start_t.empty() || end_t.empty()) {
      return ErrorJson(
          "invalid_argument",
          "plugin, key, start_time, and end_time are required strings");
    }
    const std::string puid = args.isMember("puid") && args["puid"].isString()
                                 ? args["puid"].asString()
                                 : "";
    const auto recs =
        model.GetPluginContext(plugin, key, puid, std::nullopt, start_t, end_t);
    Json::Value items(Json::arrayValue);
    for (const auto& r : recs) items.append(RecordToJson(r));
    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(recs.size());
    data["items"] = std::move(items);
    model.RecordAction("Plugin.Context_GetContextByTimestamp",
                       std::to_string(recs.size()));
    return SuccessData(std::move(data));
  }

  return ErrorJson("unsupported_action", "Unsupported action: " + n);
}

}  // namespace context_domain
