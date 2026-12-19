#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>
#include <dali-ui-foundation/public-api/views/text-controls/label.h>
#include <dali/public-api/signals/connection-tracker.h>
#include <dlog.h>
#include <glib.h>

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/camera_model.h"
#include "oneui_dali/components.h"
#include "provider/camera_fg_provider.h"
#include "provider/camera_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.camera";
constexpr const char* kLogTag = "DALI_CAMERA_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::LayoutAlignment;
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

class CameraUiApp final : public action_common::OneUiAppBase,
                          public Dali::ConnectionTracker {
 public:
  CameraUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~CameraUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<camera_domain::CameraModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed CameraModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Camera", "One UI Viewfinder & Scene AI");

    // Top row: Viewfinder frame (left) + Scene Analysis & Controls (right)
    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    viewfinder_col_ = StackLayout::New();
    viewfinder_col_.SetOrientation(StackOrientation::VERTICAL);
    viewfinder_col_.SetSpacing(10.0f);
    viewfinder_col_.SetRequestedWidth(MATCH_PARENT);
    viewfinder_col_.SetRequestedHeight(WRAP_CONTENT);
    viewfinder_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.55f));

    side_col_ = StackLayout::New();
    side_col_.SetOrientation(StackOrientation::VERTICAL);
    side_col_.SetSpacing(12.0f);
    side_col_.SetRequestedWidth(MATCH_PARENT);
    side_col_.SetRequestedHeight(WRAP_CONTENT);
    side_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(viewfinder_col_);
    split_row_.Add(side_col_);
    scaffold_->Content().Add(split_row_);

    // Bottom: Capture History Filmstrip card
    history_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Recent Captures");
    scaffold_->Content().Add(history_card_->Root());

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
      auto& model =
          set->Keep(std::make_unique<camera_domain::CameraModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(std::make_shared<camera_domain::CameraViewFactory>(
              ViewRegistry()));
      set->Keep(
             std::make_unique<rpc_port::implcamera::stub::TizenActionCamera>())
          .Listen(std::make_shared<camera_domain::CameraFgFactory>(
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

  void OnExternalStateChanged() override {
    dlog_print(DLOG_INFO, kLogTag,
               "External StateStore update detected; refreshing Camera UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    CameraUiApp* self;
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
    btn.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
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
    if (!model_ || !viewfinder_col_ || !side_col_ || !history_card_) return;
    const auto st = model_->GetStatus();
    const std::string mode = model_->Mode();
    const std::string flash = model_->Flash();
    const int timer = model_->TimerSec();
    const std::string zoom = model_->Zoom();
    const int captures = model_->CaptureCount();
    const auto analysis = model_->LatestAnalysis();
    const bool ready = st.attached && st.power == "on" &&
                       st.shutter.value_or("closed") == "open";

    ClearChildren(viewfinder_col_);
    ClearChildren(side_col_);

    // 1. Live Viewfinder Frame
    auto frame = StackLayout::New();
    frame.SetOrientation(StackOrientation::VERTICAL);
    frame.SetSpacing(14.0f);
    frame.SetPadding(16.0f);
    frame.SetRequestedWidth(MATCH_PARENT);
    frame.SetRequestedHeight(300.0f);
    frame.SetCornerRadius(24.0f);
    frame.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    frame.SetBackgroundColor(ready ? Hex(0x182534) : Hex(0x2B191B));
    frame.SetProperty(Dali::Actor::Property::NAME, "camera.viewfinder");

    // Top badge strip inside viewfinder
    auto badges = StackLayout::New();
    badges.SetOrientation(StackOrientation::HORIZONTAL);
    badges.SetSpacing(8.0f);
    badges.Add(MakeBadge(ready ? "LIVE PREVIEW" : "SHUTTER BLOCKED",
                         ready ? Hex(0x1D9A55) : Hex(0xDB332A), Hex(0xFFFFFF)));
    badges.Add(MakeBadge("MODE: " + mode, Hex(0x26384E), Hex(0xE8F1FC)));
    badges.Add(MakeBadge("FLASH: " + flash, Hex(0x26384E), Hex(0xFBBF24)));
    badges.Add(MakeBadge("TIMER: " + std::to_string(timer) + "s", Hex(0x26384E),
                         Hex(0xE8F1FC)));
    badges.Add(MakeBadge("ZOOM: " + zoom, Hex(0x0381FE), Hex(0xFFFFFF)));
    frame.Add(badges);

    // Center reticle / status panel
    auto center = StackLayout::New();
    center.SetOrientation(StackOrientation::VERTICAL);
    center.SetSpacing(6.0f);
    center.SetPadding(24.0f);
    center.SetRequestedWidth(MATCH_PARENT);
    center.SetRequestedHeight(156.0f);
    center.SetCornerRadius(18.0f);
    center.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    center.SetBackgroundColor(ready ? Hex(0x0F1A26, 0.85f)
                                    : Hex(0x1E0F12, 0.9f));

    auto reticle =
        Dali::Ui::Label::New(ready ? "[  +  ]   1080p HDR  ·  AF-C LOCKED"
                                   : "[  X  ]   PRIVACY SHUTTER / POWER OFF");
    reticle.SetFontSize(Tokens().typography.title_sp - 2.0f);
    reticle.SetTextColor(ready ? Hex(0x7CC4FA) : Hex(0xFCA5A5));
    center.Add(reticle);

    auto scene_line = Dali::Ui::Label::New(
        (analysis.has_value()
             ? ("AI Scene: " + analysis->scene + "  |  " + analysis->lighting)
             : std::string("Tap Analyze View to detect scene"))
            .c_str());
    scene_line.SetFontSize(Tokens().typography.body_sp);
    scene_line.SetTextColor(Hex(0xDCE7F3));
    center.Add(scene_line);

    auto counter_line = Dali::Ui::Label::New(
        ("Shutter Count: " + std::to_string(captures) +
         " photos  |  Analyses: " + std::to_string(model_->AnalysisCount()) +
         "  |  View: " + st.view)
            .c_str());
    counter_line.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    counter_line.SetTextColor(Hex(0x9FB3C8));
    center.Add(counter_line);
    frame.Add(center);

    // Bottom shutter + quick controls row inside viewfinder
    auto shutter_row = StackLayout::New();
    shutter_row.SetOrientation(StackOrientation::HORIZONTAL);
    shutter_row.SetSpacing(10.0f);
    shutter_row.Add(MakePill("Capture Photo", true, Hex(0xFFFFFF), [this]() {
      model_->TakePhoto();
      ScheduleRefresh();
    }));
    shutter_row.Add(MakePill("Analyze View", true, Hex(0x38BDF8), [this]() {
      model_->AnalyzeView();
      ScheduleRefresh();
    }));
    for (const std::string z : {"0.6x", "1x", "2x", "3x"}) {
      shutter_row.Add(MakePill(z, zoom == z, Hex(0xFBBF24), [this, z]() {
        model_->SetZoom(z);
        ScheduleRefresh();
      }));
    }
    frame.Add(shutter_row);
    viewfinder_col_.Add(frame);

    // Mode Selector Row
    auto mode_row = StackLayout::New();
    mode_row.SetOrientation(StackOrientation::HORIZONTAL);
    mode_row.SetSpacing(8.0f);
    for (const std::string m : {"Photo", "Portrait", "Night", "Video", "Pro"}) {
      mode_row.Add(MakePill(m, mode == m, Hex(0xFBBF24), [this, m]() {
        model_->SetMode(m);
        ScheduleRefresh();
      }));
    }
    viewfinder_col_.Add(mode_row);

    // 2. Side Column: Scene Analysis Overlay Card + Hardware Status Card
    oneui_dali::OneUiCard ai_card(Tokens(), "Scene Analysis (AnalyzeView)");
    if (analysis.has_value()) {
      oneui_dali::OneUiListItem s1(
          Tokens(), {"Scene", analysis->scene,
                     "#" + std::to_string(model_->AnalysisCount()), false,
                     false, false, "camera.analysis.scene"});
      ai_card.AddChild(s1.Root());
      oneui_dali::OneUiListItem s2(
          Tokens(), {"Objects", analysis->objects, "", false, false, false,
                     "camera.analysis.objects"});
      ai_card.AddChild(s2.Root());
      oneui_dali::OneUiListItem s3(
          Tokens(), {"Lighting", analysis->lighting, "", false, false, false,
                     "camera.analysis.lighting"});
      ai_card.AddChild(s3.Root());
      auto tip = Dali::Ui::Label::New(analysis->suggestion.c_str());
      tip.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      tip.SetTextColor(Hex(0x7CC4FA));
      ai_card.AddChild(tip);
    }
    side_col_.Add(ai_card.Root());

    oneui_dali::OneUiCard hw_card(Tokens(), "Camera Hardware Status");
    oneui_dali::OneUiListItem h1(
        Tokens(), {"Module Attached", st.attached ? "Connected" : "Detached",
                   st.power + " / " + st.shutter.value_or("n/a"), false, false,
                   false, "camera.hw.status"});
    hw_card.AddChild(h1.Root());

    auto hw_btns = StackLayout::New();
    hw_btns.SetOrientation(StackOrientation::HORIZONTAL);
    hw_btns.SetSpacing(6.0f);
    hw_btns.Add(MakePill(st.power == "on" ? "Power: ON" : "Power: OFF",
                         st.power == "on", Hex(0x1D9A55), [this, st]() {
                           model_->SetPower(st.power == "on" ? "off" : "on");
                           ScheduleRefresh();
                         }));
    const bool open = st.shutter.value_or("closed") == "open";
    hw_btns.Add(MakePill(open ? "Shutter: OPEN" : "Shutter: CLOSED", open,
                         Hex(0x38BDF8), [this, open]() {
                           model_->SetShutter(open ? "closed" : "open");
                           ScheduleRefresh();
                         }));
    hw_btns.Add(MakePill(
        "Flash: " + flash, flash != "off", Hex(0xFBBF24), [this, flash]() {
          const std::string next =
              flash == "off" ? "auto" : (flash == "auto" ? "on" : "off");
          model_->SetFlash(next);
          ScheduleRefresh();
        }));
    hw_card.AddChild(hw_btns);
    side_col_.Add(hw_card.Root());

    // 3. Recent Captures Filmstrip
    history_card_->ClearItems();
    auto strip = StackLayout::New();
    strip.SetOrientation(StackOrientation::HORIZONTAL);
    strip.SetSpacing(10.0f);
    strip.SetRequestedWidth(MATCH_PARENT);
    for (const auto& c : model_->RecentCaptures(4)) {
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(3.0f);
      card.SetPadding(10.0f);
      card.SetBackgroundColor(Col(Tokens().colors.surface_variant));
      card.SetCornerRadius(16.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      auto t = Dali::Ui::Label::New((c.id + " · " + c.mode).c_str());
      t.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      t.SetTextColor(Hex(0xFFFFFF));
      card.Add(t);
      auto sub = Dali::Ui::Label::New(
          (c.zoom + " · flash " + c.flash + " · " + c.scene_tag).c_str());
      sub.SetFontSize(11.0f);
      sub.SetTextColor(Hex(0x9FB3C8));
      card.Add(sub);
      strip.Add(card);
    }
    history_card_->AddChild(strip);

    scaffold_->SetSubtitle("Captures: " + std::to_string(captures) +
                           "  |  Power: " + st.power +
                           "  |  Shutter: " + st.shutter.value_or("detached") +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"camera.viewfinder",
                             "",
                             "Viewfinder",
                             "Live camera preview with mode/flash/timer/zoom",
                             {24, 96, 580, 300},
                             {24, 96, 580, 300},
                             true,
                             true,
                             mode + " " + zoom,
                             "image",
                             std::to_string(captures),
                             ""});
    ViewRegistry().Register({"camera.analysis.card",
                             "",
                             "Card",
                             "AI scene analysis overlay card",
                             {620, 96, 380, 210},
                             {620, 96, 380, 210},
                             false,
                             true,
                             analysis ? analysis->scene : "Idle",
                             "region",
                             analysis ? analysis->lighting : "",
                             ""});
    ViewRegistry().Register({"camera.history.card",
                             "",
                             "List",
                             "Recent shutter captures filmstrip",
                             {24, 460, 976, 120},
                             {24, 460, 976, 120},
                             false,
                             true,
                             "Recent Captures",
                             "list",
                             std::to_string(captures),
                             ""});
  }

  std::unique_ptr<camera_domain::CameraModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout split_row_;
  StackLayout viewfinder_col_;
  StackLayout side_col_;
  std::unique_ptr<oneui_dali::OneUiCard> history_card_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  CameraUiApp app(argc, argv);
  return app.Run();
}
