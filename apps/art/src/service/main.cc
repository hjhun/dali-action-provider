#include <dlog.h>

#include <memory>

#include "model/art_model.h"
#include "plugin/art_plugin_handler.h"
#include "provider/art_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.art";
constexpr const char* kLogTag = "DALI_ART_SVC";

class ArtServiceApp final : public service_common::ServiceAppBase {
 public:
  ArtServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<art_domain::ArtModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok =
        InstallTidlBindings([](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model =
              set->Keep(std::make_unique<art_domain::ArtModel>(worker_store));
          set->Keep(std::make_unique<rpc_port::implart::stub::TizenActionArt>())
              .Listen(std::make_shared<art_domain::ArtBgFactory>(model));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model = std::make_shared<art_domain::ArtModel>(worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return art_domain::HandleArtPluginAction(*model, req);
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
  std::unique_ptr<art_domain::ArtModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  ArtServiceApp svc;
  return svc.Run(argc, argv);
}
