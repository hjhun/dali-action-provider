#include "plugin/video_plugin_handler.h"

#include <map>
#include <string>

namespace video_domain {

plugin_common::PluginResponse HandleVideoPluginAction(
    VideoModel& model, const plugin_common::PluginRequest& req) {
  if (req.action_name == "Tv_Tizen.Action.Plugin.Content_Find") {
    std::string term;
    const auto& q = req.arguments["query"];
    if (q.isArray() && !q.empty() && q[0].isString()) term = q[0].asString();
    const std::string genre = req.arguments.get("genre", "").asString();
    const int limit = req.arguments.get("limit", 20).asInt();
    const auto matches = model.SearchVideos(term, genre, "", false, limit);

    Json::Value results(Json::arrayValue);
    std::map<std::string, int> genre_counts;
    std::map<std::string, int> provider_counts;
    for (const auto& v : matches) {
      Json::Value r(Json::objectValue);
      r["target"] =
          (v.source_type == "live") ? ("channel:9-1") : ("vod:" + v.id);
      r["kind"] = (v.source_type == "live") ? "live" : "vod";
      r["title"] = v.title;
      if (!v.genres.empty()) {
        r["genre"] = v.genres[0];
        genre_counts[v.genres[0]]++;
      }
      r["provider"] = v.provider;
      provider_counts[v.provider]++;
      if (v.running_time_sec > 0) r["duration_seconds"] = v.running_time_sec;
      if (!v.synopsis.empty()) r["short_description"] = v.synopsis;
      if (!v.age_rating.empty()) r["age_rating"] = v.age_rating;
      results.append(std::move(r));
    }
    Json::Value genres(Json::arrayValue);
    for (const auto& [g, c] : genre_counts) {
      Json::Value o(Json::objectValue);
      o["genre"] = g;
      o["count"] = c;
      genres.append(std::move(o));
    }
    Json::Value providers(Json::arrayValue);
    for (const auto& [p, c] : provider_counts) {
      Json::Value o(Json::objectValue);
      o["provider"] = p;
      o["count"] = c;
      providers.append(std::move(o));
    }
    Json::Value data(Json::objectValue);
    data["count"] = static_cast<int>(matches.size());
    data["total"] = static_cast<int>(matches.size());
    data["search_complete"] = true;
    data["results"] = std::move(results);
    data["genres"] = std::move(genres);
    data["providers"] = std::move(providers);

    Json::Value root(Json::objectValue);
    root["status"] = "success";
    root["data"] = std::move(data);
    model.RecordAction("Plugin.Content_Find",
                       term + " -> " + std::to_string(matches.size()));
    return plugin_common::PluginResponse::Ok(root, false);
  }

  if (req.action_name == "Tv_Tizen.Action.Plugin.Content_ListPrograms") {
    const std::string ch = req.arguments.get("channel", "9-1").asString();
    std::string resolved;
    std::string svc;
    const auto progs = model.ListPrograms(ch, resolved, svc);
    Json::Value arr(Json::arrayValue);
    for (const auto& p : progs) {
      Json::Value o(Json::objectValue);
      o["title"] = p.title;
      o["utc_start_time"] = static_cast<Json::Int64>(p.utc_start_time);
      o["iso_start_time"] = p.iso_start_time;
      o["duration_seconds"] = p.duration_seconds;
      if (!p.genre.empty()) o["genre"] = p.genre;
      arr.append(std::move(o));
    }
    Json::Value data(Json::objectValue);
    data["channel"] = resolved;
    data["service_name"] = svc;
    data["count"] = static_cast<int>(progs.size());
    data["programs"] = std::move(arr);
    Json::Value root(Json::objectValue);
    root["status"] = "success";
    root["data"] = std::move(data);
    model.RecordAction("Plugin.Content_ListPrograms", resolved);
    return plugin_common::PluginResponse::Ok(root, false);
  }

  if (req.action_name == "Tv_Tizen.Action.Plugin.Content_Play") {
    const std::string target = req.arguments.get("target", "").asString();
    Json::Value root(Json::objectValue);
    if (target.empty()) {
      root["status"] = "error";
      root["message"] = "target is required";
      Json::Value err(Json::objectValue);
      err["code"] = "invalid_argument";
      root["error"] = std::move(err);
      return plugin_common::PluginResponse::Ok(root, false);
    }
    const bool is_live = target.rfind("channel:", 0) == 0;
    std::string vid_id = target;
    if (target.rfind("vod:", 0) == 0) vid_id = target.substr(4);
    if (is_live) {
      model.PlayItem("VID-008", "KBS1 Live News", "other");
    } else {
      model.PlayItem(vid_id, "", "movie");
    }
    Json::Value data(Json::objectValue);
    data["target"] = target;
    data["kind"] = is_live ? "live" : "vod";
    data["playing"] = true;
    if (is_live) {
      data["channel"] = target.substr(8);
      data["service_name"] = "KBS1";
    }
    data["app_id"] = "org.tizen.dali.video";
    root["status"] = "success";
    root["data"] = std::move(data);
    model.RecordAction("Plugin.Content_Play", target);
    return plugin_common::PluginResponse::Ok(root, false);
  }

  if (req.action_name == "Tv_Tizen.Action.Plugin.Media_PlayVideo") {
    const std::string path = req.arguments.get("filePath", "").asString();
    const auto res = model.PlayFile(path, "internal");
    Json::Value root(Json::objectValue);
    root["error"] = res.success ? "" : res.reason;
    return plugin_common::PluginResponse::Ok(root, false);
  }

  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace video_domain
