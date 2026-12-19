#include <dlog.h>

#include <memory>

#include "model/music_model.h"
#include "provider/music_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.music";
constexpr const char* kLogTag = "DALI_MUSIC_SVC";

class MusicServiceApp final : public service_common::ServiceAppBase {
 public:
  MusicServiceApp() : service_common::ServiceAppBase(kPkgId) {}

 protected:
  bool OnServiceCreate() override {
    model_ = std::make_unique<music_domain::MusicModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }
    stub_ = std::make_unique<rpc_port::implmusic::stub::TizenActionMusic>();
    stub_->Listen(std::make_shared<music_domain::MusicBgFactory>(*model_));

    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }

  void OnServiceTerminate() override {
    stub_.reset();
    model_.reset();
  }

 private:
  std::unique_ptr<music_domain::MusicModel> model_;
  std::unique_ptr<rpc_port::implmusic::stub::TizenActionMusic> stub_;
};

}  // namespace

int main(int argc, char** argv) {
  MusicServiceApp svc;
  return svc.Run(argc, argv);
}
