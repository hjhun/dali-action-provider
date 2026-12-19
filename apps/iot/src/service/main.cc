#include <dlog.h>

#include <memory>

#include "model/iot_model.h"
#include "provider/iot_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.iot";
constexpr const char* kLogTag = "DALI_IOT_SVC";

class IotServiceApp final : public service_common::ServiceAppBase {
 public:
  IotServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<iot_domain::IotModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::impliot::stub::TizenActionIoT>();
    stub_->Listen(std::make_shared<iot_domain::IotBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<iot_domain::IotModel> model_;
  std::unique_ptr<rpc_port::impliot::stub::TizenActionIoT> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  IotServiceApp svc;
  return svc.Run(argc, argv);
}
