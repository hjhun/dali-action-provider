#pragma once

#include "plugin_common/plugin_abi.h"
#include "settings_store.h"

namespace settings_domain {

// Dispatches all 13 bundled Tv_Tizen.Action.Plugin.Settings_* actions against
// the package-owned SettingsDomainStore (inside <service-application>).
plugin_common::PluginResponse HandleSettingsPluginAction(
    SettingsDomainStore& domain, const plugin_common::PluginRequest& req);

}  // namespace settings_domain
