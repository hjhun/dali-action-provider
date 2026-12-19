#include <dlog.h>

#include <memory>

#include "model/broadcast_model.h"
#include "plugin/broadcast_plugin_handler.h"
#include "provider/broadcast_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.broadcast";
constexpr const char* kLogTag = "DALI_BROADCAST_SVC";

class BroadcastServiceApp final : public service_common::ServiceAppBase {
 public:
  BroadcastServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<broadcast_domain::BroadcastModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implbroadcast::stub::TizenActionBroadcast>();
    stub_->Listen(std::make_shared<broadcast_domain::BroadcastBgFactory>(*model_));
    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {
          return broadcast_domain::HandleBroadcastPluginAction(*model_, req);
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
  std::unique_ptr<broadcast_domain::BroadcastModel> model_;
  std::unique_ptr<rpc_port::implbroadcast::stub::TizenActionBroadcast> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  BroadcastServiceApp svc;
  return svc.Run(argc, argv);
}
