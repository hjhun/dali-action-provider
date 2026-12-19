#include <dlog.h>

#include <memory>

#include "model/context_model.h"
#include "plugin/context_plugin_handler.h"
#include "provider/context_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.context";
constexpr const char* kLogTag = "DALI_CONTEXT_SVC";

class ContextServiceApp final : public service_common::ServiceAppBase {
 public:
  ContextServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<context_domain::ContextModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok =
        InstallTidlBindings([](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<context_domain::ContextModel>(worker_store));
          set->Keep(std::make_unique<
                        rpc_port::implcontext::stub::TizenActionContext>())
              .Listen(
                  std::make_shared<context_domain::ContextBgFactory>(model));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model =
              std::make_shared<context_domain::ContextModel>(worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return context_domain::HandleContextPluginAction(*model, req);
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
  std::unique_ptr<context_domain::ContextModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  ContextServiceApp svc;
  return svc.Run(argc, argv);
}
