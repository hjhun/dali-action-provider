#include <dlog.h>

#include <memory>

#include "model/photo_model.h"
#include "plugin/photo_plugin_handler.h"
#include "provider/photo_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.photo";
constexpr const char* kLogTag = "DALI_PHOTO_SVC";

class PhotoServiceApp final : public service_common::ServiceAppBase {
 public:
  PhotoServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<photo_domain::PhotoModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok = InstallTidlBindings([](action_common::StateStore&
                                                     worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<photo_domain::PhotoModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implphoto::stub::TizenActionPhoto>())
          .Listen(std::make_shared<photo_domain::PhotoBgFactory>(model));
      return set;
    });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model = std::make_shared<photo_domain::PhotoModel>(worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return photo_domain::HandlePhotoPluginAction(*model, req);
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
  std::unique_ptr<photo_domain::PhotoModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  PhotoServiceApp svc;
  return svc.Run(argc, argv);
}
