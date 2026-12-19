#include <dlog.h>

#include <memory>

#include "model/art_model.h"
#include "plugin/art_plugin_handler.h"
#include "provider/art_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.art";
constexpr const char* kLogTag = "DALI_ART_SVC";

class ArtServiceApp final : public service_common::ServiceAppBase {
 public:
  ArtServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<art_domain::ArtModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implart::stub::TizenActionArt>();
    stub_->Listen(std::make_shared<art_domain::ArtBgFactory>(*model_));
    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {
          return art_domain::HandleArtPluginAction(*model_, req);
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
  std::unique_ptr<art_domain::ArtModel> model_;
  std::unique_ptr<rpc_port::implart::stub::TizenActionArt> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  ArtServiceApp svc;
  return svc.Run(argc, argv);
}
