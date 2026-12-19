#include <dlog.h>

#include <memory>

#include "model/camera_model.h"
#include "provider/camera_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.camera";
constexpr const char* kLogTag = "DALI_CAMERA_SVC";

class CameraServiceApp final : public service_common::ServiceAppBase {
 public:
  CameraServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<camera_domain::CameraModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implcamera::stub::TizenActionCamera>();
    stub_->Listen(std::make_shared<camera_domain::CameraBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<camera_domain::CameraModel> model_;
  std::unique_ptr<rpc_port::implcamera::stub::TizenActionCamera> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  CameraServiceApp svc;
  return svc.Run(argc, argv);
}
