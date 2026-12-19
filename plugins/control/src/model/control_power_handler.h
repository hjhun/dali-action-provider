#pragma once

#include "plugin_common/plugin_abi.h"

namespace plugin_control {

// SAFE simulated power state ONLY — never calls system poweroff/reboot.
plugin_common::PluginResponse HandleControlPluginAction(
    const plugin_common::PluginRequest& req);

bool SimulatedPowerStateIsOn();

}  // namespace plugin_control
