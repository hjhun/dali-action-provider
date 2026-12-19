#include <dlog.h>

#include <memory>

#include "model/context_model.h"
#include "plugin/context_plugin_handler.h"
#include "provider/context_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.context";
constexpr const char* kLogTag = "DALI_CONTEXT_SVC";

class ContextServiceApp final : public service_common::ServiceAppBase {
 public:
  ContextServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<context_domain::ContextModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implcontext::stub::TizenActionContext>();
    stub_->Listen(std::make_shared<context_domain::ContextBgFactory>(*model_));
    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {
          return context_domain::HandleContextPluginAction(*model_, req);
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
  std::unique_ptr<context_domain::ContextModel> model_;
  std::unique_ptr<rpc_port::implcontext::stub::TizenActionContext> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  ContextServiceApp svc;
  return svc.Run(argc, argv);
}
