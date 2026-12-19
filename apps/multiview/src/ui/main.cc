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
#include <functional>
#include <memory>
#include <string>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/multiview_model.h"
#include "oneui_dali/components.h"
#include "provider/multiview_fg_provider.h"
#include "provider/multiview_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.multiview";
constexpr const char* kLogTag = "DALI_MULTIVIEW_UI";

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

class MultiViewUiApp final : public action_common::OneUiAppBase,
                             public Dali::ConnectionTracker {
 public:
  MultiViewUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~MultiViewUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<multiview_domain::MultiviewModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed MultiviewModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "MultiView", "Samsung Split-Screen & PIP Studio");

    mode_bar_ = StackLayout::New();
    mode_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    mode_bar_.SetSpacing(8.0f);
    mode_bar_.SetRequestedWidth(MATCH_PARENT);
    mode_bar_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(mode_bar_);

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    preview_col_ = StackLayout::New();
    preview_col_.SetOrientation(StackOrientation::VERTICAL);
    preview_col_.SetSpacing(12.0f);
    preview_col_.SetRequestedWidth(MATCH_PARENT);
    preview_col_.SetRequestedHeight(WRAP_CONTENT);
    preview_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.6f));

    side_col_ = StackLayout::New();
    side_col_.SetOrientation(StackOrientation::VERTICAL);
    side_col_.SetSpacing(12.0f);
    side_col_.SetRequestedWidth(MATCH_PARENT);
    side_col_.SetRequestedHeight(WRAP_CONTENT);
    side_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(preview_col_);
    split_row_.Add(side_col_);
    scaffold_->Content().Add(split_row_);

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
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<multiview_domain::MultiviewModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<multiview_domain::MultiviewViewFactory>(
                  ViewRegistry()));
          set->Keep(std::make_unique<
                        rpc_port::implmultiview::stub::TizenActionMultiView>())
              .Listen(std::make_shared<multiview_domain::MultiviewFgFactory>(
                  model, [this](const std::string& act) {
                    PostToUi([this, act] {
                      action_common::TraceOk("action_out", act,
                                             "source=fg_tidl");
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
    MultiViewUiApp* self;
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
    while (layout.GetChildCount() > 0) layout.Remove(layout.GetChildAt(0));
  }

  Dali::Ui::TextButton MakePill(const std::string& label, bool active,
                                UiColor active_bg,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(11.0f, 11.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(16.0f);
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
    pill.SetPadding(9.0f, 9.0f, 4.0f, 4.0f);
    pill.SetBackgroundColor(bg);
    pill.SetCornerRadius(12.0f);
    pill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    auto lbl = Dali::Ui::Label::New(text.c_str());
    lbl.SetFontSize(11.0f);
    lbl.SetTextColor(fg);
    pill.Add(lbl);
    return pill;
  }

  Dali::Ui::View BuildPaneCard(const multiview_domain::ScreenSlot& sc,
                               UiColor accent) {
    auto pane = StackLayout::New();
    pane.SetOrientation(StackOrientation::VERTICAL);
    pane.SetSpacing(10.0f);
    pane.SetPadding(16.0f);
    pane.SetRequestedWidth(MATCH_PARENT);
    pane.SetRequestedHeight(210.0f);
    pane.SetCornerRadius(20.0f);
    pane.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    pane.SetBackgroundColor(sc.is_focused ? Hex(0x182C42) : Hex(0x1C222B));
    const float w = (sc.size_level == "large")
                        ? 1.6f
                        : (sc.size_level == "small" ? 0.7f : 1.0f);
    pane.SetLayoutParams(StackLayoutParams::New().SetWeight(w));

    auto top = StackLayout::New();
    top.SetOrientation(StackOrientation::HORIZONTAL);
    top.SetSpacing(6.0f);
    top.Add(MakeBadge(sc.slot_id + " · " + sc.position, accent, Hex(0x0B0F17)));
    if (sc.is_focused) {
      top.Add(MakeBadge("SOUND FOCUS", Hex(0x1D9A55), Hex(0xFFFFFF)));
    }
    top.Add(MakeBadge(sc.size_level, Hex(0x334155), Hex(0xE2E8F0)));
    pane.Add(top);

    auto title = Dali::Ui::Label::New(sc.app_name.c_str());
    title.SetFontSize(Tokens().typography.title_sp - 2.0f);
    title.SetTextColor(sc.app_id.empty() ? Hex(0x94A3B8) : Hex(0xFFFFFF));
    pane.Add(title);

    auto id_lbl = Dali::Ui::Label::New(
        (sc.app_id.empty() ? std::string("No app assigned") : sc.app_id)
            .c_str());
    id_lbl.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    id_lbl.SetTextColor(Hex(0x9FB3C8));
    pane.Add(id_lbl);
    return pane;
  }

  void RefreshContent() {
    if (!model_ || !mode_bar_ || !preview_col_ || !side_col_) return;
    const auto l = model_->GetLayoutSnapshot();

    ClearChildren(mode_bar_);
    ClearChildren(preview_col_);
    ClearChildren(side_col_);

    // 1. Mode Switcher Bar
    mode_bar_.Add(MakePill("Split 2", l.active && l.layout_type == "split2",
                           Hex(0x38BDF8), [this]() {
                             model_->LaunchSplit(
                                 "split2",
                                 {{"slot1", "org.tizen.dali.broadcast"},
                                  {"slot2", "org.tizen.dali.browser"}},
                                 nullptr);
                             ScheduleRefresh();
                           }));
    mode_bar_.Add(MakePill("Split 3", l.active && l.layout_type == "split3",
                           Hex(0x38BDF8), [this]() {
                             model_->LaunchSplit(
                                 "split3",
                                 {{"slot1", "org.tizen.dali.broadcast"},
                                  {"slot2", "org.tizen.dali.browser"},
                                  {"slot3", "org.tizen.dali.gaming"}},
                                 nullptr);
                             ScheduleRefresh();
                           }));
    mode_bar_.Add(MakePill("PIP Mode", l.active && l.layout_type == "pip",
                           Hex(0xFBBF24), [this]() {
                             model_->OpenPip("org.tizen.dali.video", nullptr);
                             ScheduleRefresh();
                           }));
    if (l.active && l.layout_type == "pip") {
      mode_bar_.Add(MakePill("Swap PIP", false, Hex(0x38BDF8), [this]() {
        model_->SwapPip(nullptr);
        ScheduleRefresh();
      }));
    }
    if (l.active && !l.fullscreen_slot.empty()) {
      mode_bar_.Add(MakePill("Restore Layout", true, Hex(0x1D9A55), [this]() {
        model_->SetScreenSize("slot1", "equal", nullptr);
        ScheduleRefresh();
      }));
    }
    mode_bar_.Add(MakePill(l.active ? "Close MultiView" : "Launch MultiView",
                           l.active, Hex(0xEF4444), [this, l]() {
                             if (l.active) {
                               model_->Close();
                             } else {
                               model_->Launch(nullptr);
                             }
                             ScheduleRefresh();
                           }));

    // 2. Live Split-Screen / PIP Visual Preview Canvas
    auto canvas = StackLayout::New();
    canvas.SetOrientation(StackOrientation::VERTICAL);
    canvas.SetSpacing(14.0f);
    canvas.SetPadding(18.0f);
    canvas.SetRequestedWidth(MATCH_PARENT);
    canvas.SetRequestedHeight(WRAP_CONTENT);
    canvas.SetCornerRadius(24.0f);
    canvas.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    canvas.SetBackgroundColor(Hex(0x101722));
    canvas.SetProperty(Dali::Actor::Property::NAME, "multiview.layout.preview");

    auto badge_row = StackLayout::New();
    badge_row.SetOrientation(StackOrientation::HORIZONTAL);
    badge_row.SetSpacing(8.0f);
    badge_row.Add(MakeBadge(l.active ? ("ACTIVE · " + l.layout_type) : "OFF",
                            l.active ? Hex(0x0381FE) : Hex(0x475569),
                            Hex(0xFFFFFF)));
    if (l.active && l.layout_type == "pip") {
      badge_row.Add(MakeBadge("PIP CORNER: " + l.pip_corner, Hex(0xFBBF24),
                              Hex(0x0B0F17)));
    }
    if (!l.fullscreen_slot.empty()) {
      badge_row.Add(MakeBadge("FULLSCREEN: " + l.fullscreen_slot, Hex(0xDB2777),
                              Hex(0xFFFFFF)));
    }
    canvas.Add(badge_row);

    if (!l.active || l.screens.empty()) {
      auto empty = Dali::Ui::Label::New(
          "MultiView is off. Select Split 2, Split 3, or PIP Mode to start.");
      empty.SetFontSize(Tokens().typography.body_sp);
      empty.SetTextColor(Hex(0x94A3B8));
      canvas.Add(empty);
    } else {
      auto pane_row = StackLayout::New();
      pane_row.SetOrientation(StackOrientation::HORIZONTAL);
      pane_row.SetSpacing(12.0f);
      pane_row.SetRequestedWidth(MATCH_PARENT);
      const UiColor accents[4] = {Hex(0x38BDF8), Hex(0xFBBF24), Hex(0xA78BFA),
                                  Hex(0x34D399)};
      for (size_t i = 0; i < l.screens.size(); ++i) {
        pane_row.Add(BuildPaneCard(l.screens[i], accents[i % 4]));
      }
      canvas.Add(pane_row);
    }
    preview_col_.Add(canvas);

    // 3. Side Column: Running Apps & Supported Apps
    oneui_dali::OneUiCard run_card(Tokens(), "Running Apps");
    for (const auto& a : model_->GetRunningApps()) {
      oneui_dali::OneUiListItem row(
          Tokens(), {a.name, a.app_id, "Active", false, false, false,
                     "multiview.run." + a.app_id});
      run_card.AddChild(row.Root());
    }
    side_col_.Add(run_card.Root());

    oneui_dali::OneUiCard sup_card(Tokens(), "Supported Apps (slot2)");
    for (const auto& a : model_->GetSupportedApps("slot2")) {
      oneui_dali::OneUiListItem row(
          Tokens(), {a.name, a.app_id, "Ready", false, false, true,
                     "multiview.sup." + a.app_id});
      sup_card.AddChild(row.Root());
    }
    side_col_.Add(sup_card.Root());

    scaffold_->SetSubtitle(
        l.active ? ("Layout: " + l.layout_type +
                    "  |  Panes: " + std::to_string(l.screens.size()) +
                    "  |  Corner: " + l.pip_corner +
                    "  |  Last: " + model_->LastAction())
                 : ("MultiView Off  |  Last: " + model_->LastAction()));

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"multiview.layout.preview",
                             "",
                             "LayoutPreview",
                             "Live Split-Screen / PIP visual layout preview",
                             {24, 150, 580, 300},
                             {24, 150, 580, 300},
                             true,
                             true,
                             l.active ? l.layout_type : "off",
                             "region",
                             std::to_string(l.screens.size()),
                             ""});
    ViewRegistry().Register({"multiview.running.list",
                             "",
                             "List",
                             "Apps currently running in MultiView",
                             {620, 150, 380, 180},
                             {620, 150, 380, 180},
                             false,
                             true,
                             "Running Apps",
                             "list",
                             std::to_string(model_->GetRunningApps().size()),
                             ""});
    ViewRegistry().Register(
        {"multiview.supported.list",
         "",
         "List",
         "Supported apps available for MultiView slots",
         {620, 350, 380, 220},
         {620, 350, 380, 220},
         false,
         true,
         "Supported Apps",
         "list",
         std::to_string(model_->GetSupportedApps("slot2").size()),
         ""});
  }

  std::unique_ptr<multiview_domain::MultiviewModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout mode_bar_;
  StackLayout split_row_;
  StackLayout preview_col_;
  StackLayout side_col_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  MultiViewUiApp app(argc, argv);
  return app.Run();
}
