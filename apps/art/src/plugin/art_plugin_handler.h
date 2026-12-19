#pragma once

#include "model/art_model.h"
#include "plugin_common/plugin_abi.h"

namespace art_domain {

plugin_common::PluginResponse HandleArtPluginAction(
    ArtModel& model,
    const plugin_common::PluginRequest& req);

}  // namespace art_domain
