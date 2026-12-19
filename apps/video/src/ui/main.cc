#include <app_control.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>

#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "model/video_model.h"
#include "oneui_dali/components.h"
#include "provider/video_view_provider.h"
#include "provider/video_fg_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.video";
constexpr const char* kLogTag = "DALI_VIDEO_UI";

struct CatalogRow {
  const char* name;
  const char* kind;
};

constexpr CatalogRow kRows[] = {
    {"Tizen.Action.Video_Control", "FG TIDL (UI)"},
    {"Tizen.Action.Video_GetCurrent", "FG TIDL (UI)"},
    {"Tizen.Action.Video_Play", "FG TIDL (UI)"},
    {"Tizen.Action.Video_PlayFile", "FG TIDL (UI)"},
    {"Tizen.Action.Video_SearchAndPlay", "FG TIDL (UI)"},
    {"Tizen.Action.Video_SetState", "FG TIDL (UI)"},
    {"Tizen.Action.Video_SetSubtitle", "FG TIDL (UI)"},
    {"Tizen.Action.Video_AddToWatchlist", "BG TIDL (Service)"},
    {"Tizen.Action.Video_GetDetails", "BG TIDL (Service)"},
    {"Tizen.Action.Video_GetSeriesEpisodes", "BG TIDL (Service)"},
    {"Tizen.Action.Video_GetWatchlist", "BG TIDL (Service)"},
    {"Tizen.Action.Video_RemoveFromWatchlist", "BG TIDL (Service)"},
};

class VideoUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  VideoUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {
    ConfigureOneUi();
  }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<video_domain::VideoModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Video", "Video, Media & Content");

    status_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Provider Status");
    actions_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Registered Actions");
    scaffold_->Content().Add(status_card_->Root());
    scaffold_->Content().Add(actions_card_->Root());

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(window, nullptr);

    RefreshContent();

    view_stub_ = std::make_unique<rpc_port::implview::stub::TizenActionView>();
    view_stub_->Listen(std::make_shared<video_domain::VideoViewFactory>(ViewRegistry()));

    tidl_stub_ = std::make_unique<rpc_port::implvideo::stub::TizenActionVideo>();
    tidl_stub_->Listen(std::make_shared<video_domain::VideoFgFactory>(
        *model_, [this](const std::string& act) {
          scaffold_->SetStatusText("Action: " + act);
          RefreshContent();
        }));

    dlog_print(DLOG_INFO, kLogTag, "%s UI ready", kPkgId);
    return true;
  }

  void OnExternalStateChanged() override { RefreshContent(); }
  void OnLocaleUpdated() override { RefreshContent(); }



 private:
  void RefreshContent() {
    if (!model_ || !status_card_ || !actions_card_) {
      return;
    }
    scaffold_->SetSubtitle("Video, Media & Content  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {"Package", "org.tizen.dali.video",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "video.status.summary"});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {
      oneui_dali::OneUiListItem row(
          Tokens(), {r.name, r.kind, "Ready", false, false, true,
                      std::string("video.action.") + r.name});
      actions_card_->AddChild(row.Root());
    }

    ViewRegistry().Clear();
    ViewRegistry().Register({"video.header",
                             "",
                             "Header",
                             "Video One UI header",
                             {24, 16, 976, 64},
                             {24, 16, 976, 64},
                             false,
                             true,
                             "Video",
                             "header",
                             "",
                             ""});
    ViewRegistry().Register({"video.status.summary",
                             "",
                             "ListItem",
                             "Synced package status summary",
                             {24, 100, 976, 64},
                             {24, 100, 976, 64},
                             true,
                             true,
                             "Package Status",
                             "listitem",
                             model_->LastAction(),
                             ""});
  }

  std::unique_ptr<video_domain::VideoModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;
  std::unique_ptr<rpc_port::implvideo::stub::TizenActionVideo> tidl_stub_;
};

}  // namespace

int main(int argc, char** argv) {
  VideoUiApp app(argc, argv);
  return app.Run();
}
