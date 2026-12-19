#include <dlog.h>

#include <memory>

#include "model/broadcast_model.h"
#include "plugin/broadcast_plugin_handler.h"
#include "provider/broadcast_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.broadcast";
constexpr const char* kLogTag = "DALI_BROADCAST_SVC";

class BroadcastServiceApp final : public service_common::ServiceAppBase {
 public:
  BroadcastServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<broadcast_domain::BroadcastModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok =
        InstallTidlBindings([](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<broadcast_domain::BroadcastModel>(worker_store));
          set->Keep(std::make_unique<
                        rpc_port::implbroadcast::stub::TizenActionBroadcast>())
              .Listen(std::make_shared<broadcast_domain::BroadcastBgFactory>(
                  model));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model =
              std::make_shared<broadcast_domain::BroadcastModel>(worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return broadcast_domain::HandleBroadcastPluginAction(*model,
                                                                     req);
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
  std::unique_ptr<broadcast_domain::BroadcastModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  BroadcastServiceApp svc;
  return svc.Run(argc, argv);
}
