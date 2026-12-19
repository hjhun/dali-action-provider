#pragma once

#include "model/video_model.h"
#include "plugin_common/plugin_abi.h"

namespace video_domain {

plugin_common::PluginResponse HandleVideoPluginAction(
    VideoModel& model,
    const plugin_common::PluginRequest& req);

}  // namespace video_domain
