#include "model/control_power_handler.h"

#include <atomic>

namespace plugin_control {
namespace {

std::atomic<bool> g_simulated_power_on{true};

}  // namespace

bool SimulatedPowerStateIsOn() { return g_simulated_power_on.load(); }

plugin_common::PluginResponse HandleControlPluginAction(
    const plugin_common::PluginRequest& req) {
  // IMPORTANT: Strictly simulated power state for safe VM/host execution.
  // Never calls device poweroff, reboot, or systemd power targets.
  if (req.action_name == "Tv_Tizen.Action.Plugin.Control_PowerOff") {
    g_simulated_power_on.store(false);
    Json::Value root(Json::objectValue);
    root["error"] = "";
    root["simulated"] = true;
    root["power_state"] = "off";
    return plugin_common::PluginResponse::Ok(root, false);
  }
  if (req.action_name == "Tv_Tizen.Action.Plugin.Control_PowerOn") {
    g_simulated_power_on.store(true);
    Json::Value root(Json::objectValue);
    root["error"] = "";
    root["simulated"] = true;
    root["power_state"] = "on";
    return plugin_common::PluginResponse::Ok(root, false);
  }
  Json::Value root(Json::objectValue);
  root["error"] = "Unsupported action: " + req.action_name;
  return plugin_common::PluginResponse::Ok(root, false);
}

}  // namespace plugin_control
