#include "model/control_power_handler.h"

#include <gtest/gtest.h>

namespace {

TEST(PluginControlTest, SafeSimulatedPowerCycle) {
  plugin_common::PluginRequest req;
  req.arguments = Json::Value(Json::objectValue);

  req.action_name = "Tv_Tizen.Action.Plugin.Control_PowerOff";
  auto off = plugin_control::HandleControlPluginAction(req);
  EXPECT_EQ(off.payload["error"].asString(), "");
  EXPECT_TRUE(off.payload["simulated"].asBool());
  EXPECT_FALSE(plugin_control::SimulatedPowerStateIsOn());

  req.action_name = "Tv_Tizen.Action.Plugin.Control_PowerOn";
  auto on = plugin_control::HandleControlPluginAction(req);
  EXPECT_EQ(on.payload["error"].asString(), "");
  EXPECT_TRUE(on.payload["simulated"].asBool());
  EXPECT_TRUE(plugin_control::SimulatedPowerStateIsOn());

  req.action_name = "Tv_Tizen.Action.Plugin.Control_Unknown";
  auto bad = plugin_control::HandleControlPluginAction(req);
  EXPECT_FALSE(bad.payload["error"].asString().empty());
}

}  // namespace
