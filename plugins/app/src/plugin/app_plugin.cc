#include "model/app_catalog_handler.h"
#include "plugin_common/plugin_abi.h"

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {
  return plugin_common::ExecutePluginAction(action_model_json, result,
                                            plugin_app::HandleAppPluginAction);
}
