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
    // TIDL stub runs on the tizen-core IPC worker with its own StateStore.
    const bool stubs_ok = InstallTidlBindings([](action_common::StateStore&
                                                     worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<video_domain::VideoModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implvideo::stub::TizenActionVideo>())
          .Listen(std::make_shared<video_domain::VideoBgFactory>(model));
      return set;
    });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stub");
      return false;
    }
    if (!EnablePluginBridge([](action_common::StateStore& worker_store) {
          auto model = std::make_shared<video_domain::VideoModel>(worker_store);
          return plugin_common::PluginDispatchFn(
              [model](const plugin_common::PluginRequest& req) {
                return video_domain::HandleVideoPluginAction(*model, req);
              });
        })) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to start plugin IPC bridge");
      return false;
    }
    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    model_.reset();
  }

 private:
  std::unique_ptr<video_domain::VideoModel> model_;
};

}  // namespace

int main(int argc, char** argv) {
  VideoServiceApp svc;
  return svc.Run(argc, argv);
}
