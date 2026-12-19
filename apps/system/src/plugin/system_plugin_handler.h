#pragma once

#include "model/system_model.h"
#include "plugin_common/plugin_abi.h"

namespace system_domain {

plugin_common::PluginResponse HandleSystemPluginAction(
    SystemModel& model,
    const plugin_common::PluginRequest& req);

}  // namespace system_domain
