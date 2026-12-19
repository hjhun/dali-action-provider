#pragma once

#include "plugin_common/plugin_abi.h"

namespace plugin_screen {

plugin_common::PluginResponse HandleScreenPluginAction(
    const plugin_common::PluginRequest& req);

}  // namespace plugin_screen
