#include <dlog.h>

#include <memory>

#include "model/calendar_model.h"
#include "provider/calendar_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.calendar";
constexpr const char* kLogTag = "DALI_CALENDAR_SVC";

class CalendarServiceApp final : public service_common::ServiceAppBase {
 public:
  CalendarServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<calendar_domain::CalendarModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implcalendar::stub::TizenActionCalendar>();
    stub_->Listen(std::make_shared<calendar_domain::CalendarBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<calendar_domain::CalendarModel> model_;
  std::unique_ptr<rpc_port::implcalendar::stub::TizenActionCalendar> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  CalendarServiceApp svc;
  return svc.Run(argc, argv);
}
