#include "plugin/broadcast_plugin_handler.h"

#include <string>
#include <vector>

namespace broadcast_domain {
namespace {

Json::Value ChannelJson(const ChannelItem& c) {
  Json::Value o(Json::objectValue);
  o["Id"] = std::to_string(c.major) + "-" + std::to_string(c.minor);
  o["Major"] = c.major;
  o["Minor"] = c.minor;
  o["Name"] = c.name;
  if (!c.service_id.empty()) o["ServiceId"] = c.service_id;
  if (!c.service_provider.empty()) o["ServiceProvider"] = c.service_provider;
  o["ChannelSourceId"] = c.channel_source_id;
  return o;
}

ChannelItem ParseChannel(const Json::Value& v) {
  ChannelItem c;
  if (v.isObject()) {
    c.major = v.get("Major", 0).asInt();
    c.minor = v.get("Minor", 0).asInt();
    c.name = v.get("Name", "").asString();
  }
  return c;
}

Json::Value StatusJson(bool ok, const std::string& reason) {
  Json::Value s(Json::objectValue);
  s["Success"] = ok;
  s["Reason"] = reason;
  return s;
}

Json::Value WrapReturn(bool ok, const std::string& reason, Json::Value result) {
  Json::Value root(Json::objectValue);
  root["return"] = StatusJson(ok, reason);
  root["result"] = std::move(result);
  return root;
}

}  // namespace

plugin_common::PluginResponse HandleBroadcastPluginAction(
    BroadcastModel& model, const plugin_common::PluginRequest& req) {
  const std::string& name = req.action_name;
  const auto& args = req.arguments;

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_SearchChannels") {
    const std::string ch_name = args.get("Name", "").asString();
    std::optional<int> maj, min;
    if (args.isMember("Major") && args["Major"].isInt())
      maj = args["Major"].asInt();
    if (args.isMember("Minor") && args["Minor"].isInt())
      min = args["Minor"].asInt();
    const int limit = args.get("Limit", 20).asInt();
    Json::Value arr(Json::arrayValue);
    for (const auto& c : model.SearchChannels(ch_name, maj, min, limit)) {
      arr.append(ChannelJson(c));
    }
    model.RecordAction("Plugin.SearchChannels", ch_name);
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_GetPrograms") {
    std::optional<int> maj, min;
    std::string cname;
    if (args.isMember("Channel") && args["Channel"].isObject()) {
      const auto ch = ParseChannel(args["Channel"]);
      if (ch.major > 0) maj = ch.major;
      if (ch.minor > 0) min = ch.minor;
      cname = ch.name;
    }
    const int limit = args.get("Limit", 20).asInt();
    Json::Value arr(Json::arrayValue);
    for (const auto& p : model.GetPrograms(maj, min, cname, limit)) {
      Json::Value o(Json::objectValue);
      o["Title"] = p.title;
      ChannelItem ch{
          p.channel_major, p.channel_minor, p.channel_name, "", "", 1, false};
      o["Channel"] = ChannelJson(ch);
      o["StartTime"] = p.start_time;
      o["EndTime"] = p.end_time;
      if (!p.genre.empty()) o["Genre"] = p.genre;
      if (!p.age_rating.empty()) o["AgeRating"] = p.age_rating;
      if (!p.description.empty()) o["Description"] = p.description;
      o["IsLive"] = p.is_live;
      arr.append(std::move(o));
    }
    model.RecordAction("Plugin.GetPrograms", cname);
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_GetFavoriteLists") {
    Json::Value arr(Json::arrayValue);
    for (const auto& f : model.GetFavoriteLists()) {
      Json::Value o(Json::objectValue);
      o["ListId"] = f.list_id;
      o["Name"] = f.name;
      o["ChannelCount"] = f.channel_count;
      arr.append(std::move(o));
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_GetChannelsFromFavoriteList") {
    const int lid = args["FavoriteList"].get("ListId", 1).asInt();
    Json::Value arr(Json::arrayValue);
    for (const auto& c : model.GetChannelsFromFavoriteList(lid)) {
      arr.append(ChannelJson(c));
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_CheckChannelInFavoriteList") {
    const auto ch = ParseChannel(args["Channel"]);
    const int lid = args["FavoriteList"].get("ListId", 1).asInt();
    const bool ok = model.IsChannelInFavoriteList(lid, ch.major, ch.minor);
    Json::Value res(Json::nullValue);
    if (ok) {
      res = Json::Value(Json::objectValue);
      res["ListId"] = lid;
      res["Name"] = args["FavoriteList"].get("Name", "My Favorites").asString();
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(res)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_AddChannelToFavoriteList") {
    const auto ch = ParseChannel(args["Channel"]);
    const int lid = args["FavoriteList"].get("ListId", 1).asInt();
    const auto r =
        model.AddChannelToFavoriteList(lid, ch.major, ch.minor, ch.name);
    return plugin_common::PluginResponse::Ok(StatusJson(r.success, r.reason),
                                             false);
  }

  if (name ==
      "Tv_Tizen.Action.Plugin.Broadcast_RemoveChannelFromFavoriteList") {
    const auto ch = ParseChannel(args["Channel"]);
    const int lid = args["FavoriteList"].get("ListId", 1).asInt();
    const auto r =
        model.RemoveChannelFromFavoriteList(lid, ch.major, ch.minor, ch.name);
    return plugin_common::PluginResponse::Ok(StatusJson(r.success, r.reason),
                                             false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_GetReservations") {
    Json::Value arr(Json::arrayValue);
    for (const auto& r : model.GetReservations()) {
      Json::Value o(Json::objectValue);
      o["Id"] = r.id;
      o["Channel"] = ChannelJson(r.channel);
      o["StartTime"] = r.start_time;
      if (!r.end_time.empty()) o["EndTime"] = r.end_time;
      if (!r.repeat.empty()) o["Repeat"] = r.repeat;
      o["Kind"] = r.kind;
      arr.append(std::move(o));
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_AddReservation") {
    ReservationItem r;
    r.channel = ParseChannel(args["Channel"]);
    if (args.isMember("Program") && args["Program"].isObject()) {
      r.program_title =
          args["Program"].get("Title", "Scheduled Program").asString();
    }
    r.start_time = args.get("StartTime", "").asString();
    r.end_time = args.get("EndTime", "").asString();
    r.repeat = args.get("Repeat", "once").asString();
    r.kind = args.get("Kind", "viewing").asString();
    ReservationItem saved;
    const auto res = model.AddReservation(r, &saved);
    Json::Value out(Json::nullValue);
    if (res.success) {
      out = Json::Value(Json::objectValue);
      out["Id"] = saved.id;
      out["Channel"] = ChannelJson(saved.channel);
      out["StartTime"] = saved.start_time;
      out["Kind"] = saved.kind;
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(res.success, res.reason, std::move(out)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_CancelReservation") {
    const std::string id = args.get("Id", "").asString();
    const auto res = model.CancelReservation(id);
    return plugin_common::PluginResponse::Ok(
        StatusJson(res.success, res.reason), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_GetPvrRecordings") {
    Json::Value arr(Json::arrayValue);
    for (const auto& r : model.GetPvrRecordings()) {
      Json::Value o(Json::objectValue);
      o["Path"] = r.path;
      o["ChannelName"] = r.channel_name;
      o["ProgramName"] = r.program_name;
      o["Size"] = r.size_mb;
      o["Duration"] = r.duration_sec;
      o["StartTime"] = r.start_time;
      arr.append(std::move(o));
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_PlayPvrRecording") {
    const auto res = model.PlayPvrRecording(args.get("Path", "").asString());
    return plugin_common::PluginResponse::Ok(
        StatusJson(res.success, res.reason), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_DeletePvrRecording") {
    const auto res = model.DeletePvrRecording(args.get("Path", "").asString());
    return plugin_common::PluginResponse::Ok(
        StatusJson(res.success, res.reason), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_GetDeletedChannels") {
    Json::Value arr(Json::arrayValue);
    for (const auto& c : model.GetDeletedChannels()) {
      arr.append(ChannelJson(c));
    }
    return plugin_common::PluginResponse::Ok(
        WrapReturn(true, "", std::move(arr)), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_DeleteChannels") {
    std::vector<ChannelItem> items;
    if (args["channels"].isArray()) {
      for (const auto& el : args["channels"]) items.push_back(ParseChannel(el));
    }
    const auto res = model.DeleteChannels(items);
    return plugin_common::PluginResponse::Ok(
        StatusJson(res.success, res.reason), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_RestoreDeletedChannels") {
    std::vector<ChannelItem> items;
    if (args["channels"].isArray()) {
      for (const auto& el : args["channels"]) items.push_back(ParseChannel(el));
    }
    const auto res = model.RestoreDeletedChannels(items);
    return plugin_common::PluginResponse::Ok(
        StatusJson(res.success, res.reason), false);
  }

  if (name == "Tv_Tizen.Action.Plugin.Broadcast_RestoreAllDeletedChannels") {
    const auto res = model.RestoreAllDeletedChannels();
    return plugin_common::PluginResponse::Ok(
        StatusJson(res.success, res.reason), false);
  }

  return plugin_common::PluginResponse::Error("Unsupported action: " + name);
}

}  // namespace broadcast_domain
