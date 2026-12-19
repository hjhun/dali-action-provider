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
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok =
        InstallTidlBindings([](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<multiview_domain::MultiviewModel>(worker_store));
          set->Keep(std::make_unique<
                        rpc_port::implmultiview::stub::TizenActionMultiView>())
              .Listen(std::make_shared<multiview_domain::MultiviewBgFactory>(
                  model));
          return set;
        });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    model_.reset();
  }

 private:
  std::unique_ptr<multiview_domain::MultiviewModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  MultiviewServiceApp svc;
  return svc.Run(argc, argv);
}
