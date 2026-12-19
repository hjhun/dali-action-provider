#include "model/screen_analyze_handler.h"

#include <gtest/gtest.h>

namespace {

TEST(PluginScreenTest, AnalyzeStructuredOutputAndValidation) {
  plugin_common::PluginRequest req;
  req.action_name = "Tv_Tizen.Action.Plugin.Screen_Analyze";
  req.arguments = Json::Value(Json::objectValue);

  // Missing prompt -> error
  auto bad = plugin_screen::HandleScreenPluginAction(req);
  EXPECT_FALSE(bad.payload["error"].asString().empty());

  req.arguments["prompt"] = "What is the current volume level on screen?";
  auto ok = plugin_screen::HandleScreenPluginAction(req);
  EXPECT_EQ(ok.payload["error"].asString(), "");
  EXPECT_EQ(ok.payload["content_type"].asString(), "sound_mixer");
  EXPECT_NE(ok.payload["description"].asString().find("1024x768"),
            std::string::npos);
}

}  // namespace
