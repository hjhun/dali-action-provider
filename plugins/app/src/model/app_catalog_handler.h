#pragma once

#include "plugin_common/plugin_abi.h"

namespace plugin_app {

plugin_common::PluginResponse HandleAppPluginAction(
    const plugin_common::PluginRequest& req);

}  // namespace plugin_app
