#include <dlog.h>

#include <memory>

#include "model/appaccount_model.h"
#include "provider/appaccount_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.appaccount";
constexpr const char* kLogTag = "DALI_APPACCOUNT_SVC";

class AppaccountServiceApp final : public service_common::ServiceAppBase {
 public:
  AppaccountServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<appaccount_domain::AppaccountModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implappaccount::stub::TizenActionAppAccount>();
    stub_->Listen(std::make_shared<appaccount_domain::AppaccountBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<appaccount_domain::AppaccountModel> model_;
  std::unique_ptr<rpc_port::implappaccount::stub::TizenActionAppAccount> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  AppaccountServiceApp svc;
  return svc.Run(argc, argv);
}
