#include "plugin_common/plugin_bridge_client.h"

namespace {
constexpr const char* kServiceAppId = "org.tizen.dali.broadcast.service";
}

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {
  return plugin_common::ForwardPluginAction(kServiceAppId, action_model_json,
                                            result);
}
