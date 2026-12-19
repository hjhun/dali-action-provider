#include "plugin/system_plugin_handler.h"

#include <string>

namespace system_domain {
namespace {

Json::Value VolumeToJson(const VolumeOutput& out) {
  Json::Value obj(Json::objectValue);
  obj["Level"] = out.level;
  obj["Muted"] = out.muted;
  return obj;
}

plugin_common::PluginResponse WrapVolumeOp(const VolumeOpResult& r,
                                           bool include_result = true) {
  plugin_common::PluginResponse resp;
  resp.success = r.success;
  resp.reason = r.reason;
  resp.wrap_return = true;
  if (include_result && r.output.has_value()) {
    resp.payload = VolumeToJson(*r.output);
  } else {
    resp.payload = Json::Value(Json::nullValue);
  }
  return resp;
}

plugin_common::PluginResponse FlatStatusOp(const VolumeOpResult& r) {
  plugin_common::PluginResponse resp;
  resp.success = r.success;
  resp.reason = r.reason;
  resp.wrap_return = false;
  resp.payload = Json::Value(Json::nullValue);
  return resp;
}

bool ExtractInt(const Json::Value& args, const char* key, int& out) {
  if (!args.isMember(key) || !args[key].isInt()) return false;
  out = args[key].asInt();
  return true;
}

plugin_common::PluginResponse DispatchSpeakerAction(
    SystemModel& model, const std::string& output_id, const std::string& op,
    const plugin_common::PluginRequest& req, bool flat_mute) {
  if (op == "Get") {
    const auto out = model.GetOutput(output_id);
    if (!out.has_value() || !out->active) {
      return WrapVolumeOp(
          {false, "unavailable: " + output_id + " speaker not active",
           std::nullopt},
          true);
    }
    model.RecordAction(req.action_name, std::to_string(out->level) + "%");
    return WrapVolumeOp({true, "", out}, true);
  }
  if (op == "Set") {
    int level = 0;
    if (!ExtractInt(req.arguments, "level", level)) {
      return WrapVolumeOp(
          {false, "invalid: missing integer 'level'", std::nullopt}, false);
    }
    const auto r = model.SetVolume(output_id, level);
    if (r.success) {
      model.RecordAction(req.action_name,
                         "level=" + std::to_string(r.output->level));
    }
    return WrapVolumeOp(r, true);
  }
  if (op == "Raise") {
    int step = 0;
    if (!ExtractInt(req.arguments, "step", step)) {
      return WrapVolumeOp(
          {false, "invalid: missing integer 'step'", std::nullopt}, false);
    }
    const auto r = model.RaiseVolume(output_id, step);
    if (r.success) {
      model.RecordAction(req.action_name, "step=" + std::to_string(step) +
                                              " -> " +
                                              std::to_string(r.output->level));
    }
    return WrapVolumeOp(r, r.success);
  }
  if (op == "Lower") {
    int step = 0;
    if (!ExtractInt(req.arguments, "step", step)) {
      return WrapVolumeOp(
          {false, "invalid: missing integer 'step'", std::nullopt}, false);
    }
    const auto r = model.LowerVolume(output_id, step);
    if (r.success) {
      model.RecordAction(req.action_name, "step=" + std::to_string(step) +
                                              " -> " +
                                              std::to_string(r.output->level));
    }
    return WrapVolumeOp(r, r.success);
  }
  if (op == "Mute") {
    const auto r = model.Mute(output_id);
    if (r.success) model.RecordAction(req.action_name, "muted=true");
    return flat_mute ? FlatStatusOp(r) : WrapVolumeOp(r, false);
  }
  if (op == "Unmute") {
    const auto r = model.Unmute(output_id);
    if (r.success) model.RecordAction(req.action_name, "muted=false");
    return flat_mute ? FlatStatusOp(r) : WrapVolumeOp(r, false);
  }
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}

}  // namespace

plugin_common::PluginResponse HandleSystemPluginAction(
    SystemModel& model, const plugin_common::PluginRequest& req) {
  const std::string& n = req.action_name;
  // Bluetooth Speaker / Headset (6 actions; Mute/Unmute use flat Success/Reason
  // schema)
  if (n == "Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume")
    return DispatchSpeakerAction(model, "bt", "Get", req, true);
  if (n == "Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume")
    return DispatchSpeakerAction(model, "bt", "Set", req, true);
  if (n == "Tv_Tizen.Action.Plugin.System_RaiseBtSpeakerVolume")
    return DispatchSpeakerAction(model, "bt", "Raise", req, true);
  if (n == "Tv_Tizen.Action.Plugin.System_LowerBtSpeakerVolume")
    return DispatchSpeakerAction(model, "bt", "Lower", req, true);
  if (n == "Tv_Tizen.Action.Plugin.System_MuteBtSpeakerVolume")
    return DispatchSpeakerAction(model, "bt", "Mute", req, true);
  if (n == "Tv_Tizen.Action.Plugin.System_UnmuteBtSpeakerVolume")
    return DispatchSpeakerAction(model, "bt", "Unmute", req, true);

  // Wi-Fi Multiroom Speaker (6 actions; all use return wrapper schema)
  if (n == "Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume")
    return DispatchSpeakerAction(model, "wifi", "Get", req, false);
  if (n == "Tv_Tizen.Action.Plugin.System_SetWifiSpeakerVolume")
    return DispatchSpeakerAction(model, "wifi", "Set", req, false);
  if (n == "Tv_Tizen.Action.Plugin.System_RaiseWifiSpeakerVolume")
    return DispatchSpeakerAction(model, "wifi", "Raise", req, false);
  if (n == "Tv_Tizen.Action.Plugin.System_LowerWifiSpeakerVolume")
    return DispatchSpeakerAction(model, "wifi", "Lower", req, false);
  if (n == "Tv_Tizen.Action.Plugin.System_MuteWifiSpeakerVolume")
    return DispatchSpeakerAction(model, "wifi", "Mute", req, false);
  if (n == "Tv_Tizen.Action.Plugin.System_UnmuteWifiSpeakerVolume")
    return DispatchSpeakerAction(model, "wifi", "Unmute", req, false);

  return plugin_common::PluginResponse::Error("Unsupported action: " + n);
}

}  // namespace system_domain
