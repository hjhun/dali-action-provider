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
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok = InstallTidlBindings([](action_common::StateStore&
                                                     worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<health_domain::HealthModel>(worker_store));
      set->Keep(
             std::make_unique<rpc_port::implhealth::stub::TizenActionHealth>())
          .Listen(std::make_shared<health_domain::HealthBgFactory>(model));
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
  std::unique_ptr<health_domain::HealthModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  HealthServiceApp svc;
  return svc.Run(argc, argv);
}
