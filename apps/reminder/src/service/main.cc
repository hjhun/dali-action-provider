#include <dlog.h>

#include <memory>

#include "model/reminder_model.h"
#include "provider/reminder_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.reminder";
constexpr const char* kLogTag = "DALI_REMINDER_SVC";

class ReminderServiceApp final : public service_common::ServiceAppBase {
 public:
  ReminderServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<reminder_domain::ReminderModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implreminder::stub::TizenActionReminder>();
    stub_->Listen(std::make_shared<reminder_domain::ReminderBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<reminder_domain::ReminderModel> model_;
  std::unique_ptr<rpc_port::implreminder::stub::TizenActionReminder> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  ReminderServiceApp svc;
  return svc.Run(argc, argv);
}
