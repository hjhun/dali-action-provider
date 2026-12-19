#include <dlog.h>

#include <memory>

#include "model/gaming_model.h"
#include "provider/gaming_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.gaming";
constexpr const char* kLogTag = "DALI_GAMING_SVC";

class GamingServiceApp final : public service_common::ServiceAppBase {
 public:
  GamingServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<gaming_domain::GamingModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implgaming::stub::TizenActionGaming>();
    stub_->Listen(std::make_shared<gaming_domain::GamingBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<gaming_domain::GamingModel> model_;
  std::unique_ptr<rpc_port::implgaming::stub::TizenActionGaming> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  GamingServiceApp svc;
  return svc.Run(argc, argv);
}
