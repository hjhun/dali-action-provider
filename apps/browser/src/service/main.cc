#include <dlog.h>

#include <memory>

#include "model/browser_model.h"
#include "provider/browser_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.browser";
constexpr const char* kLogTag = "DALI_BROWSER_SVC";

class BrowserServiceApp final : public service_common::ServiceAppBase {
 public:
  BrowserServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<browser_domain::BrowserModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implbrowser::stub::TizenActionBrowser>();
    stub_->Listen(std::make_shared<browser_domain::BrowserBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<browser_domain::BrowserModel> model_;
  std::unique_ptr<rpc_port::implbrowser::stub::TizenActionBrowser> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  BrowserServiceApp svc;
  return svc.Run(argc, argv);
}
