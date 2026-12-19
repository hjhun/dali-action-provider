#include <dlog.h>

#include <memory>

#include "model/multiview_model.h"
#include "provider/multiview_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.multiview";
constexpr const char* kLogTag = "DALI_MULTIVIEW_SVC";

class MultiviewServiceApp final : public service_common::ServiceAppBase {
 public:
  MultiviewServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<multiview_domain::MultiviewModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implmultiview::stub::TizenActionMultiView>();
    stub_->Listen(std::make_shared<multiview_domain::MultiviewBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<multiview_domain::MultiviewModel> model_;
  std::unique_ptr<rpc_port::implmultiview::stub::TizenActionMultiView> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  MultiviewServiceApp svc;
  return svc.Run(argc, argv);
}
