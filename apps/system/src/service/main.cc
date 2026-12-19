#include <dlog.h>

#include <memory>

#include "model/system_model.h"
#include "plugin/system_plugin_handler.h"
#include "provider/system_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.system";
constexpr const char* kLogTag = "DALI_SYSTEM_SVC";

class SystemServiceApp final : public service_common::ServiceAppBase {
 public:
  SystemServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<system_domain::SystemModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok = InstallTidlBindings([](action_common::StateStore&
                                                     worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<system_domain::SystemModel>(worker_store));
      set->Keep(
             std::make_unique<rpc_port::implsystem::stub::TizenActionSystem>())
          .Listen(std::make_shared<system_domain::SystemBgFactory>(model));
      return set;
    });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model =
              std::make_shared<system_domain::SystemModel>(worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return system_domain::HandleSystemPluginAction(*model, req);
              });
        })) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to start plugin IPC bridge");
      return false;
    }
    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    model_.reset();
  }

 private:
  std::unique_ptr<system_domain::SystemModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  SystemServiceApp svc;
  return svc.Run(argc, argv);
}
