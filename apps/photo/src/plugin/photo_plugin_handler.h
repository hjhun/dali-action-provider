#pragma once

#include "model/photo_model.h"
#include "plugin_common/plugin_abi.h"

namespace photo_domain {

plugin_common::PluginResponse HandlePhotoPluginAction(
    PhotoModel& model,
    const plugin_common::PluginRequest& req);

}  // namespace photo_domain
