#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/grid-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/grid-layout.h>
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
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/home_model.h"
#include "oneui_dali/components.h"
#include "provider/home_fg_provider.h"
#include "provider/home_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.home";
constexpr const char* kLogTag = "DALI_HOME_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::GridLayout;
using Dali::Ui::GridLayoutParams;
using Dali::Ui::GridLength;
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

std::string PageLabel(const std::string& p) {
  if (p == "live") return "Live";
  if (p == "game") return "Game";
  if (p == "art") return "Art";
  if (p == "lifestyle") return "Lifestyle";
  if (p == "apps") return "Apps";
  return "Home";
}

unsigned int PageAccent(const std::string& p) {
  if (p == "live") return 0xDC2626;
  if (p == "game") return 0x059669;
  if (p == "art") return 0xB45309;
  if (p == "lifestyle") return 0x7C3AED;
  if (p == "apps") return 0x0D9488;
  return 0x2563EB;
}

class HomeUiApp final : public action_common::OneUiAppBase,
                        public Dali::ConnectionTracker {
 public:
  HomeUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~HomeUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<home_domain::HomeModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed HomeModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "One UI Home", "Smart TV Launcher & Quick Widgets");

    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(10.0f);
    scaffold_->AddActionControl(tab_bar_);

    hero_slot_ = StackLayout::New();
    hero_slot_.SetOrientation(StackOrientation::VERTICAL);
    hero_slot_.SetRequestedWidth(MATCH_PARENT);
    hero_slot_.SetRequestedHeight(WRAP_CONTENT);

    grid_slot_ = StackLayout::New();
    grid_slot_.SetOrientation(StackOrientation::VERTICAL);
    grid_slot_.SetSpacing(10.0f);
    grid_slot_.SetRequestedWidth(MATCH_PARENT);
    grid_slot_.SetRequestedHeight(WRAP_CONTENT);

    scaffold_->Content().Add(hero_slot_);
    scaffold_->Content().Add(grid_slot_);

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(
        window, [this](const oneui_dali::ResponsiveMetrics& m) {
          compact_ = (m.breakpoint == oneui_dali::Breakpoint::kCompact);
          ScheduleRefresh();
        });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model =
              set->Keep(std::make_unique<home_domain::HomeModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<home_domain::HomeViewFactory>(
                  ViewRegistry()));
          set->Keep(
                 std::make_unique<rpc_port::implhome::stub::TizenActionHome>())
              .Listen(std::make_shared<home_domain::HomeFgFactory>(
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
    HomeUiApp* self;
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

  void RefreshContent() {
    if (!model_ || !tab_bar_ || !hero_slot_ || !grid_slot_) return;
    const std::string page = model_->GetCurrentPage();
    const unsigned int accent = PageAccent(page);

    ClearChildren(tab_bar_);
    for (const auto& p : model_->Pages()) {
      const bool active = (p == page);
      auto btn = Dali::Ui::TextButton::New(PageLabel(p).c_str());
      btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      btn.SetPadding(16.0f, 16.0f, 7.0f, 7.0f);
      btn.SetCornerRadius(Tokens().radii.button_dp);
      btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      btn.SetBackgroundColor(active ? Hex(PageAccent(p)) : Hex(0x1E293B));
      btn.SetTextColor(Hex(0xFFFFFF));
      btn.SetProperty(Dali::Actor::Property::NAME, ("home.tab." + p).c_str());
      btn.ClickedSignal().Connect(
          this, [this, p](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiTab("home.tab." + p);
            model_->SwitchPage(p);
            ScheduleRefresh();
          });
      tab_bar_.Add(btn);
    }

    ClearChildren(hero_slot_);
    auto hero = StackLayout::New();
    hero.SetOrientation(StackOrientation::VERTICAL);
    hero.SetSpacing(6.0f);
    hero.SetPadding(24.0f);
    hero.SetRequestedWidth(MATCH_PARENT);
    hero.SetRequestedHeight(156.0f);
    hero.SetCornerRadius(24.0f);
    hero.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    hero.SetBackgroundColor(Hex(accent));
    auto badge = Dali::Ui::Label::New(
        ("ACTIVE LAUNCHER PAGE  ·  " + PageLabel(page)).c_str());
    badge.SetFontSize(11.0f);
    badge.SetTextColor(Hex(0xFFFFFF, 0.85f));
    hero.Add(badge);
    auto htitle =
        Dali::Ui::Label::New(("Welcome to " + PageLabel(page)).c_str());
    htitle.SetFontSize(Tokens().typography.display_sp);
    htitle.SetTextColor(Hex(0xFFFFFF));
    hero.Add(htitle);
    auto hsub = Dali::Ui::Label::New(
        "Personalized One UI Smart TV experience powered by DALi");
    hsub.SetFontSize(Tokens().typography.body_sp);
    hsub.SetTextColor(Hex(0xFFFFFF, 0.90f));
    hero.Add(hsub);
    hero_slot_.Add(hero);

    ClearChildren(grid_slot_);
    auto hdr = Dali::Ui::Label::New("Quick Widgets");
    hdr.SetFontSize(Tokens().typography.headline_sp);
    hdr.SetTextColor(Col(Tokens().colors.on_surface));
    grid_slot_.Add(hdr);

    const auto widgets = model_->WidgetsForPage(page);
    auto grid = GridLayout::New();
    grid.SetRequestedWidth(MATCH_PARENT);
    grid.SetRequestedHeight(WRAP_CONTENT);
    grid.SetColumnSpacing(12.0f);
    grid.SetRowSpacing(12.0f);
    const int cols = compact_ ? 1 : 2;
    for (int c = 0; c < cols; ++c) {
      grid.AddColumnDefinition(GridLength::Star(1.0f));
    }
    const int rows =
        std::max(1, static_cast<int>((widgets.size() + cols - 1) / cols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(148.0f));
    }

    for (size_t i = 0; i < widgets.size(); ++i) {
      const auto& w = widgets[i];
      auto card = StackLayout::New();
      card.SetOrientation(StackOrientation::VERTICAL);
      card.SetSpacing(8.0f);
      card.SetPadding(18.0f);
      card.SetBackgroundColor(Hex(0x1E293B));
      card.SetCornerRadius(22.0f);
      card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      card.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / cols))
                               .SetColumn(static_cast<uint32_t>(i % cols)));

      auto tag = Dali::Ui::Label::New(w.badge.c_str());
      tag.SetFontSize(10.0f);
      tag.SetTextColor(Hex(w.accent_hex));
      card.Add(tag);

      auto wt = Dali::Ui::Label::New(w.title.c_str());
      wt.SetFontSize(Tokens().typography.headline_sp);
      wt.SetTextColor(Hex(0xFFFFFF));
      card.Add(wt);

      auto ws = Dali::Ui::Label::New(w.subtitle.c_str());
      ws.SetFontSize(Tokens().typography.body_sp);
      ws.SetTextColor(Hex(0xCBD5E1));
      card.Add(ws);
      grid.Add(card);
    }
    grid_slot_.Add(grid);

    scaffold_->SetSubtitle("Page: " + PageLabel(page) +
                           "  |  Widgets: " + std::to_string(widgets.size()) +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"home.active.page",
                             "",
                             "Hero",
                             "Active Home launcher showcase page",
                             {24, 96, 976, 156},
                             {24, 96, 976, 156},
                             true,
                             true,
                             PageLabel(page),
                             "tab",
                             page,
                             ""});
    ViewRegistry().Register({"home.widgets.grid",
                             "",
                             "Grid",
                             "Quick widget cards for active Home page",
                             {24, 272, 976, 310},
                             {24, 272, 976, 310},
                             false,
                             true,
                             PageLabel(page) + " Widgets",
                             "grid",
                             std::to_string(widgets.size()),
                             ""});
  }

  std::unique_ptr<home_domain::HomeModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_bar_;
  StackLayout hero_slot_;
  StackLayout grid_slot_;
  bool compact_ = false;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  HomeUiApp app(argc, argv);
  return app.Run();
}
