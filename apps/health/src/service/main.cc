#include <dlog.h>

#include <memory>

#include "model/health_model.h"
#include "provider/health_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.health";
constexpr const char* kLogTag = "DALI_HEALTH_SVC";

class HealthServiceApp final : public service_common::ServiceAppBase {
 public:
  HealthServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<health_domain::HealthModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implhealth::stub::TizenActionHealth>();
    stub_->Listen(std::make_shared<health_domain::HealthBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<health_domain::HealthModel> model_;
  std::unique_ptr<rpc_port::implhealth::stub::TizenActionHealth> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  HealthServiceApp svc;
  return svc.Run(argc, argv);
}
