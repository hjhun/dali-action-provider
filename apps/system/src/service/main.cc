#include <dlog.h>

#include <memory>

#include "model/system_model.h"
#include "plugin/system_plugin_handler.h"
#include "provider/system_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.system";
constexpr const char* kLogTag = "DALI_SYSTEM_SVC";

class SystemServiceApp final : public service_common::ServiceAppBase {
 public:
  SystemServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<system_domain::SystemModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implsystem::stub::TizenActionSystem>();
    stub_->Listen(std::make_shared<system_domain::SystemBgFactory>(*model_));
    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {
          return system_domain::HandleSystemPluginAction(*model_, req);
        })) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to start plugin IPC bridge");
      return false;
    }
    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<system_domain::SystemModel> model_;
  std::unique_ptr<rpc_port::implsystem::stub::TizenActionSystem> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  SystemServiceApp svc;
  return svc.Run(argc, argv);
}
