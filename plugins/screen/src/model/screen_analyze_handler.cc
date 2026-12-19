#include "model/screen_analyze_handler.h"

#include <algorithm>
#include <cctype>
#include <string>

namespace plugin_screen {
namespace {

std::string Lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return s;
}

}  // namespace

plugin_common::PluginResponse HandleScreenPluginAction(
    const plugin_common::PluginRequest& req) {
  if (req.action_name != "Tv_Tizen.Action.Plugin.Screen_Analyze") {
    Json::Value root(Json::objectValue);
    root["description"] = "";
    root["content_type"] = "";
    root["error"] = "Unsupported action: " + req.action_name;
    return plugin_common::PluginResponse::Ok(root, false);
  }

  const std::string prompt =
      req.arguments.isMember("prompt") && req.arguments["prompt"].isString()
          ? req.arguments["prompt"].asString()
          : "";
  if (prompt.empty()) {
    Json::Value root(Json::objectValue);
    root["description"] = "";
    root["content_type"] = "";
    root["error"] = "invalid: non-empty 'prompt' is required";
    return plugin_common::PluginResponse::Ok(root, false);
  }

  const std::string lp = Lower(prompt);
  std::string content_type = "oneui_dashboard";
  if (lp.find("movie") != std::string::npos ||
      lp.find("video") != std::string::npos) {
    content_type = "video_player";
  } else if (lp.find("game") != std::string::npos) {
    content_type = "gaming_hub";
  } else if (lp.find("weather") != std::string::npos) {
    content_type = "weather_widget";
  } else if (lp.find("volume") != std::string::npos ||
             lp.find("sound") != std::string::npos) {
    content_type = "sound_mixer";
  }

  Json::Value root(Json::objectValue);
  root["content_type"] = content_type;
  root["description"] =
      "Screen analysis for '" + prompt +
      "': Active display renders a 1024x768 Samsung One UI surface (type=" +
      content_type + ") with high-contrast cards and accessible focus targets.";
  root["error"] = "";
  return plugin_common::PluginResponse::Ok(root, false);
}

}  // namespace plugin_screen
