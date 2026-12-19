#include <dlog.h>

#include <memory>

#include "model/profile_model.h"
#include "provider/profile_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.profile";
constexpr const char* kLogTag = "DALI_PROFILE_SVC";

class ProfileServiceApp final : public service_common::ServiceAppBase {
 public:
  ProfileServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<profile_domain::ProfileModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok =
        InstallTidlBindings([](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<profile_domain::ProfileModel>(worker_store));
          set->Keep(std::make_unique<
                        rpc_port::implprofile::stub::TizenActionProfile>())
              .Listen(
                  std::make_shared<profile_domain::ProfileBgFactory>(model));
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
  std::unique_ptr<profile_domain::ProfileModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  ProfileServiceApp svc;
  return svc.Run(argc, argv);
}
