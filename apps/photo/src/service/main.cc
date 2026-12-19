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
    stub_ = std::make_unique<rpc_port::implphoto::stub::TizenActionPhoto>();
    stub_->Listen(std::make_shared<photo_domain::PhotoBgFactory>(*model_));
    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {
          return photo_domain::HandlePhotoPluginAction(*model_, req);
        })) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to start plugin IPC bridge");
      return false;
    }
    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<photo_domain::PhotoModel> model_;
  std::unique_ptr<rpc_port::implphoto::stub::TizenActionPhoto> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  PhotoServiceApp svc;
  return svc.Run(argc, argv);
}
