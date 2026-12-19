#pragma once

#include "model/context_model.h"
#include "plugin_common/plugin_abi.h"

namespace context_domain {

plugin_common::PluginResponse HandleContextPluginAction(
    ContextModel& model,
    const plugin_common::PluginRequest& req);

}  // namespace context_domain
