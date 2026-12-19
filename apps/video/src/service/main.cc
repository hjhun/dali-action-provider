#include <dlog.h>

#include <memory>

#include "model/video_model.h"
#include "plugin/video_plugin_handler.h"
#include "provider/video_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.video";
constexpr const char* kLogTag = "DALI_VIDEO_SVC";

class VideoServiceApp final : public service_common::ServiceAppBase {
 public:
  VideoServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<video_domain::VideoModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implvideo::stub::TizenActionVideo>();
    stub_->Listen(std::make_shared<video_domain::VideoBgFactory>(*model_));
    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {
          return video_domain::HandleVideoPluginAction(*model_, req);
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
  std::unique_ptr<video_domain::VideoModel> model_;
  std::unique_ptr<rpc_port::implvideo::stub::TizenActionVideo> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  VideoServiceApp svc;
  return svc.Run(argc, argv);
}
