#pragma once

#include "model/broadcast_model.h"
#include "plugin_common/plugin_abi.h"

namespace broadcast_domain {

plugin_common::PluginResponse HandleBroadcastPluginAction(
    BroadcastModel& model,
    const plugin_common::PluginRequest& req);

}  // namespace broadcast_domain
