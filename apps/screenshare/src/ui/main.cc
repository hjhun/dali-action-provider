#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>
#include <dali-ui-foundation/public-api/views/text-controls/label.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>
#include <glib.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <functional>
#include <memory>
#include <string>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/screenshare_model.h"
#include "oneui_dali/components.h"
#include "provider/screenshare_fg_provider.h"
#include "provider/screenshare_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.screenshare";
constexpr const char* kLogTag = "DALI_SCREENSHARE_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::MATCH_PARENT;
using Dali::Ui::StackLayout;
using Dali::Ui::StackLayoutParams;
using Dali::Ui::StackOrientation;
using Dali::Ui::UiColor;
using Dali::Ui::WRAP_CONTENT;

UiColor Col(const oneui_dali::RgbaColor& c) {
  return UiColor(c.r, c.g, c.b, c.a);
}

UiColor Hex(unsigned int rgb, float a = 1.0f) {
  return UiColor(static_cast<float>((rgb >> 16) & 0xFF) / 255.0f,
                 static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
                 static_cast<float>(rgb & 0xFF) / 255.0f, a);
}

std::string FormatSec(int sec) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
  return std::string(buf);
}

class ScreenShareUiApp final : public action_common::OneUiAppBase,
                               public Dali::ConnectionTracker {
 public:
  ScreenShareUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~ScreenShareUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<screenshare_domain::ScreenshareModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed ScreenshareModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Smart View", "Samsung ScreenShare & Casting");

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    main_col_ = StackLayout::New();
    main_col_.SetOrientation(StackOrientation::VERTICAL);
    main_col_.SetSpacing(12.0f);
    main_col_.SetRequestedWidth(MATCH_PARENT);
    main_col_.SetRequestedHeight(WRAP_CONTENT);
    main_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.5f));

    side_col_ = StackLayout::New();
    side_col_.SetOrientation(StackOrientation::VERTICAL);
    side_col_.SetSpacing(12.0f);
    side_col_.SetRequestedWidth(MATCH_PARENT);
    side_col_.SetRequestedHeight(WRAP_CONTENT);
    side_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(main_col_);
    split_row_.Add(side_col_);
    scaffold_->Content().Add(split_row_);

    activity_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Session Activity");
    scaffold_->Content().Add(activity_card_->Root());

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(
        window, [this](const oneui_dali::ResponsiveMetrics& m) {
          const bool compact =
              (m.breakpoint == oneui_dali::Breakpoint::kCompact);
          split_row_.SetOrientation(compact ? StackOrientation::VERTICAL
                                            : StackOrientation::HORIZONTAL);
        });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok = InstallTidlBindings([this](action_common::StateStore&
                                                         worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model = set->Keep(
          std::make_unique<screenshare_domain::ScreenshareModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(std::make_shared<screenshare_domain::ScreenshareViewFactory>(
              ViewRegistry()));
      set->Keep(std::make_unique<
                    rpc_port::implscreenshare::stub::TizenActionScreenShare>())
          .Listen(std::make_shared<screenshare_domain::ScreenshareFgFactory>(
              model, [this](const std::string& act) {
                PostToUi([this, act] {
                  action_common::TraceOk("action_out", act, "source=fg_tidl");
                  scaffold_->SetStatusText("Action: " + act);
                  ScheduleRefresh();
                });
              }));
      return set;
    });
    if (!stubs_ok) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to install TIDL stubs");
      return false;
    }

    dlog_print(DLOG_INFO, kLogTag, "%s UI ready", kPkgId);
    return true;
  }

  void OnTerminate() override {
    alive_->store(false);
    action_common::OneUiAppBase::OnTerminate();
  }

  void OnExternalStateChanged() override { ScheduleRefresh(); }
  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    ScreenShareUiApp* self;
  };

  void ScheduleRefresh() {
    if (refresh_pending_.exchange(true)) return;
    auto* ctx = new IdleRefreshCtx{alive_, this};
    g_idle_add(
        [](gpointer data) -> gboolean {
          std::unique_ptr<IdleRefreshCtx> c(static_cast<IdleRefreshCtx*>(data));
          if (c->alive && c->alive->load() && c->self) {
            c->self->refresh_pending_.store(false);
            c->self->RefreshContent();
          }
          return G_SOURCE_REMOVE;
        },
        ctx);
  }

  void ClearChildren(StackLayout layout) {
    while (layout.GetChildCount() > 0) {
      layout.Remove(layout.GetChildAt(0));
    }
  }

  Dali::Ui::TextButton MakePill(const std::string& label, bool active,
                                UiColor active_bg,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(12.0f, 12.0f, 7.0f, 7.0f);
    btn.SetCornerRadius(Tokens().radii.button_dp);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(active ? active_bg
                                  : Col(Tokens().colors.surface_variant));
    btn.SetTextColor(active ? Hex(0x0B0F17) : Col(Tokens().colors.on_surface));
    btn.SetProperty(Dali::Actor::Property::NAME, label.c_str());
    btn.ClickedSignal().Connect(
        this, [on_click, label](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick(label);
          if (on_click) on_click();
        });
    return btn;
  }

  Dali::Ui::View MakeBadge(const std::string& text, UiColor bg, UiColor fg) {
    auto pill = StackLayout::New();
    pill.SetOrientation(StackOrientation::HORIZONTAL);
    pill.SetPadding(10.0f, 10.0f, 4.0f, 4.0f);
    pill.SetBackgroundColor(bg);
    pill.SetCornerRadius(14.0f);
    pill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    auto lbl = Dali::Ui::Label::New(text.c_str());
    lbl.SetFontSize(11.0f);
    lbl.SetTextColor(fg);
    pill.Add(lbl);
    return pill;
  }

  void RefreshContent() {
    if (!model_ || !main_col_ || !side_col_ || !activity_card_) return;
    const auto s = model_->GetSessionSnapshot();

    ClearChildren(main_col_);
    ClearChildren(side_col_);

    // 1. Connected Mirror Source Hero Card
    auto hero = StackLayout::New();
    hero.SetOrientation(StackOrientation::VERTICAL);
    hero.SetSpacing(14.0f);
    hero.SetPadding(20.0f);
    hero.SetRequestedWidth(MATCH_PARENT);
    hero.SetRequestedHeight(WRAP_CONTENT);
    hero.SetCornerRadius(24.0f);
    hero.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hero.SetBackgroundColor(s.active ? Hex(0x162436) : Hex(0x23252C));
    hero.SetProperty(Dali::Actor::Property::NAME, "screenshare.source.card");

    auto badge_row = StackLayout::New();
    badge_row.SetOrientation(StackOrientation::HORIZONTAL);
    badge_row.SetSpacing(8.0f);
    if (s.active) {
      badge_row.Add(MakeBadge("CONNECTED", Hex(0x1D9A55), Hex(0xFFFFFF)));
      badge_row.Add(MakeBadge(s.protocol, Hex(0x26384E), Hex(0x7CC4FA)));
      badge_row.Add(
          MakeBadge(s.mode == "media_cast" ? "MEDIA CAST" : "MIRRORING",
                    Hex(0x0381FE), Hex(0xFFFFFF)));
      badge_row.Add(MakeBadge(s.resolution, Hex(0x26384E), Hex(0xE8F1FC)));
    } else {
      badge_row.Add(MakeBadge("DISCONNECTED", Hex(0x6B7280), Hex(0xFFFFFF)));
      badge_row.Add(MakeBadge("IDLE", Hex(0x374151), Hex(0xD1D5DB)));
    }
    hero.Add(badge_row);

    // Mirror Preview Surface
    auto stage = StackLayout::New();
    stage.SetOrientation(StackOrientation::VERTICAL);
    stage.SetSpacing(6.0f);
    stage.SetPadding(20.0f);
    stage.SetRequestedWidth(MATCH_PARENT);
    stage.SetRequestedHeight(150.0f);
    stage.SetCornerRadius(18.0f);
    stage.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    stage.SetBackgroundColor(s.active ? Hex(0x0D1724) : Hex(0x181A20));

    auto src_title = Dali::Ui::Label::New(
        (s.active ? s.sender_name : std::string("No Device Casting")).c_str());
    src_title.SetFontSize(Tokens().typography.title_sp);
    src_title.SetTextColor(s.active ? Hex(0xFFFFFF) : Hex(0x9CA3AF));
    stage.Add(src_title);

    auto media_line = Dali::Ui::Label::New(
        (s.active
             ? (s.media_title + "  ·  State: " + s.state)
             : std::string(
                   "Select a source device on the right to start Smart View"))
            .c_str());
    media_line.SetFontSize(Tokens().typography.body_sp);
    media_line.SetTextColor(s.active ? Hex(0x7CC4FA) : Hex(0x6B7280));
    stage.Add(media_line);

    auto sig_line = Dali::Ui::Label::New(
        (s.active ? ("Signal: " + s.signal_quality + "  ·  Track " +
                     std::to_string(s.track_index) + "/" +
                     std::to_string(s.track_count))
                  : std::string("Waiting for Miracast / AirPlay / Google Cast"))
            .c_str());
    sig_line.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    sig_line.SetTextColor(Hex(0x9FB3C8));
    stage.Add(sig_line);
    hero.Add(stage);

    // High-contrast progress bar for media_cast
    if (s.active && s.mode == "media_cast" && s.duration_sec > 0) {
      const float ratio = std::max(
          0.02f, std::min(1.0f, static_cast<float>(s.position_sec) /
                                    static_cast<float>(s.duration_sec)));
      auto track = StackLayout::New();
      track.SetOrientation(StackOrientation::HORIZONTAL);
      track.SetRequestedWidth(MATCH_PARENT);
      track.SetRequestedHeight(8.0f);
      track.SetCornerRadius(4.0f);
      track.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      track.SetBackgroundColor(Hex(0x2B3B50));

      auto fill = StackLayout::New();
      fill.SetRequestedWidth(0.0f);
      fill.SetRequestedHeight(8.0f);
      fill.SetCornerRadius(4.0f);
      fill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      fill.SetBackgroundColor(Hex(0x38BDF8));
      fill.SetLayoutParams(StackLayoutParams::New().SetWeight(ratio));
      track.Add(fill);

      auto rem = StackLayout::New();
      rem.SetRequestedWidth(0.0f);
      rem.SetRequestedHeight(8.0f);
      rem.SetLayoutParams(
          StackLayoutParams::New().SetWeight(std::max(0.001f, 1.0f - ratio)));
      track.Add(rem);
      hero.Add(track);

      auto time_row = StackLayout::New();
      time_row.SetOrientation(StackOrientation::HORIZONTAL);
      time_row.SetRequestedWidth(MATCH_PARENT);
      auto t_cur = Dali::Ui::Label::New(FormatSec(s.position_sec).c_str());
      t_cur.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      t_cur.SetTextColor(Hex(0xDCE7F3));
      t_cur.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      auto t_end = Dali::Ui::Label::New(FormatSec(s.duration_sec).c_str());
      t_end.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      t_end.SetTextColor(Hex(0x9FB3C8));
      time_row.Add(t_cur);
      time_row.Add(t_end);
      hero.Add(time_row);
    }

    // Cast Transport Controls (Play/Pause/Prev/Next/Mode/Stop)
    auto ctrl_row = StackLayout::New();
    ctrl_row.SetOrientation(StackOrientation::HORIZONTAL);
    ctrl_row.SetSpacing(8.0f);
    ctrl_row.Add(MakePill("Play", s.active && s.state == "playing",
                          Hex(0x1D9A55), [this]() {
                            model_->Control("play");
                            ScheduleRefresh();
                          }));
    ctrl_row.Add(MakePill("Pause", s.active && s.state == "paused",
                          Hex(0xFBBF24), [this]() {
                            model_->Control("pause");
                            ScheduleRefresh();
                          }));
    ctrl_row.Add(MakePill("-10s", false, Hex(0x38BDF8), [this]() {
      model_->Control("skip_backward", 10);
      ScheduleRefresh();
    }));
    ctrl_row.Add(MakePill("+10s", false, Hex(0x38BDF8), [this]() {
      model_->Control("skip_forward", 10);
      ScheduleRefresh();
    }));
    ctrl_row.Add(MakePill("Next", false, Hex(0x38BDF8), [this]() {
      model_->Control("item_next");
      ScheduleRefresh();
    }));
    ctrl_row.Add(MakePill("Stop Cast", s.active, Hex(0xEF4444), [this]() {
      model_->Stop();
      ScheduleRefresh();
    }));
    hero.Add(ctrl_row);

    main_col_.Add(hero);

    // 2. Side Column: Mode Switch + Available Sources
    oneui_dali::OneUiCard mode_card(Tokens(), "Session Mode");
    auto mode_row = StackLayout::New();
    mode_row.SetOrientation(StackOrientation::HORIZONTAL);
    mode_row.SetSpacing(8.0f);
    mode_row.Add(MakePill("Media Cast", s.active && s.mode == "media_cast",
                          Hex(0x0381FE), [this]() {
                            model_->SetMode("media_cast");
                            ScheduleRefresh();
                          }));
    mode_row.Add(MakePill("Mirroring", s.active && s.mode == "mirroring",
                          Hex(0x0381FE), [this]() {
                            model_->SetMode("mirroring");
                            ScheduleRefresh();
                          }));
    mode_card.AddChild(mode_row);
    side_col_.Add(mode_card.Root());

    oneui_dali::OneUiCard sources_card(Tokens(), "Available Sources");
    for (const auto& p : model_->Presets()) {
      const bool connected = s.active && s.id == p.id;
      oneui_dali::OneUiListItem item(
          Tokens(), {p.sender_name, p.protocol + " · " + p.resolution,
                     connected ? "Active" : "Connect", false, false, !connected,
                     "screenshare.preset." + p.id});
      item.Root().SetProperty(Dali::Actor::Property::NAME,
                              ("screenshare.preset." + p.id).c_str());
      sources_card.AddChild(item.Root());
    }
    side_col_.Add(sources_card.Root());

    // 3. Activity History
    activity_card_->ClearItems();
    for (const auto& entry : model_->RecentActions(4)) {
      oneui_dali::OneUiListItem item(
          Tokens(), {entry.action_name, entry.detail, entry.updated_at, false,
                     false, false, "screenshare.log"});
      activity_card_->AddChild(item.Root());
    }

    scaffold_->SetSubtitle(
        s.active ? (s.sender_name + "  |  " + s.protocol + " · " + s.mode +
                    "  |  " + s.state + "  |  " + FormatSec(s.position_sec))
                 : ("No active session  |  Last: " + model_->LastAction()));

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"screenshare.source.card",
                             "",
                             "Card",
                             "Connected mirror source card with cast controls",
                             {24, 96, 580, 340},
                             {24, 96, 580, 340},
                             true,
                             true,
                             s.active ? s.sender_name : "Idle",
                             "region",
                             s.state,
                             ""});
    ViewRegistry().Register({"screenshare.sources.list",
                             "",
                             "List",
                             "Available Smart View casting sources",
                             {620, 180, 380, 260},
                             {620, 180, 380, 260},
                             false,
                             true,
                             "Available Sources",
                             "list",
                             std::to_string(model_->Presets().size()),
                             ""});
    ViewRegistry().Register({"screenshare.activity.card",
                             "",
                             "List",
                             "Recent ScreenShare action activity",
                             {24, 460, 976, 180},
                             {24, 460, 976, 180},
                             false,
                             true,
                             "Session Activity",
                             "list",
                             std::to_string(model_->ActionCount()),
                             ""});
  }

  std::unique_ptr<screenshare_domain::ScreenshareModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout split_row_;
  StackLayout main_col_;
  StackLayout side_col_;
  std::unique_ptr<oneui_dali::OneUiCard> activity_card_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  ScreenShareUiApp app(argc, argv);
  return app.Run();
}
