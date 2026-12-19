#include "plugin/art_plugin_handler.h"

#include <string>

namespace art_domain {

plugin_common::PluginResponse HandleArtPluginAction(
    ArtModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Art_Search") {
    std::string term;
    const auto& q = req.arguments["query"];
    if (q.isArray() && !q.empty() && q[0].isString()) {
      term = q[0].asString();
    } else if (q.isString()) {
      term = q.asString();
    } else {
      Json::Value err(Json::objectValue);
      err["status"] = "error";
      err["message"] = "query must be a non-empty array of strings";
      Json::Value detail(Json::objectValue);
      detail["code"] = "invalid_argument";
      detail["details"] = "Missing required 'query' array";
      err["error"] = std::move(detail);
      return plugin_common::PluginResponse::Ok(err, false);
    }

    int limit = 10;
    if (req.arguments.isMember("limit") && req.arguments["limit"].isInt()) {
      limit = req.arguments["limit"].asInt();
      if (limit < 1) limit = 1;
      if (limit > 50) limit = 50;
    }

    const auto total_matches = model.Search(term, 50);
    const auto limited = model.Search(term, limit);

    Json::Value artworks(Json::arrayValue);
    for (const auto& a : limited) {
      Json::Value o(Json::objectValue);
      o["Id"] = a.id;
      o["Title"] = a.title;
      if (!a.artist.empty()) o["Artist"] = a.artist;
      if (a.year > 0) o["Year"] = a.year;
      if (!a.collection.empty()) o["Collection"] = a.collection;
      if (!a.medium.empty()) o["Medium"] = a.medium;
      if (!a.image_url.empty()) o["ImageUrl"] = a.image_url;
      if (!a.music_prompt.empty()) o["MusicPrompt"] = a.music_prompt;
      if (!a.music_prompt_lang.empty())
        o["MusicPromptLanguage"] = a.music_prompt_lang;
      if (!a.description.empty()) o["Description"] = a.description;
      artworks.append(std::move(o));
    }

    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(limited.size());
    data["total"] = static_cast<int>(total_matches.size());
    data["artworks"] = std::move(artworks);

    Json::Value root(Json::objectValue);
    root["status"] = "success";
    root["message"] = "Found " + std::to_string(total_matches.size()) +
                      " artwork(s) for '" + term + "'";
    root["data"] = std::move(data);

    model.RecordAction("Plugin.Art_Search",
                       term + " -> " + std::to_string(limited.size()));
    return plugin_common::PluginResponse::Ok(root, false);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace art_domain
