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
#include "model/gaming_model.h"
#include "oneui_dali/components.h"
#include "provider/gaming_fg_provider.h"
#include "provider/gaming_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.gaming";
constexpr const char* kLogTag = "DALI_GAMING_UI";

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

class GamingUiApp final : public action_common::OneUiAppBase,
                          public Dali::ConnectionTracker {
 public:
  GamingUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~GamingUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<gaming_domain::GamingModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed GamingModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Gaming Hub", "Samsung Game Bar & Cloud Arcade");

    game_bar_ = StackLayout::New();
    game_bar_.SetOrientation(StackOrientation::VERTICAL);
    game_bar_.SetSpacing(12.0f);
    game_bar_.SetPadding(18.0f);
    game_bar_.SetRequestedWidth(MATCH_PARENT);
    game_bar_.SetRequestedHeight(WRAP_CONTENT);
    game_bar_.SetCornerRadius(24.0f);
    game_bar_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    game_bar_.SetBackgroundColor(Hex(0x161B2E));
    game_bar_.SetProperty(Dali::Actor::Property::NAME, "gaming.gamebar.panel");
    scaffold_->Content().Add(game_bar_);

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    games_col_ = StackLayout::New();
    games_col_.SetOrientation(StackOrientation::VERTICAL);
    games_col_.SetSpacing(10.0f);
    games_col_.SetRequestedWidth(MATCH_PARENT);
    games_col_.SetRequestedHeight(WRAP_CONTENT);
    games_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.55f));

    side_col_ = StackLayout::New();
    side_col_.SetOrientation(StackOrientation::VERTICAL);
    side_col_.SetSpacing(12.0f);
    side_col_.SetRequestedWidth(MATCH_PARENT);
    side_col_.SetRequestedHeight(WRAP_CONTENT);
    side_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(games_col_);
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
    const bool stubs_ok = InstallTidlBindings([this](action_common::StateStore&
                                                         worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<gaming_domain::GamingModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(std::make_shared<gaming_domain::GamingViewFactory>(
              ViewRegistry()));
      set->Keep(
             std::make_unique<rpc_port::implgaming::stub::TizenActionGaming>())
          .Listen(std::make_shared<gaming_domain::GamingFgFactory>(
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
    GamingUiApp* self;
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
    pill.SetPadding(10.0f, 10.0f, 4.0f, 4.0f);
    pill.SetBackgroundColor(bg);
    pill.SetCornerRadius(12.0f);
    pill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    auto lbl = Dali::Ui::Label::New(text.c_str());
    lbl.SetFontSize(11.0f);
    lbl.SetTextColor(fg);
    pill.Add(lbl);
    return pill;
  }

  void RefreshContent() {
    if (!model_ || !game_bar_ || !games_col_ || !side_col_) return;
    const bool open = model_->IsGameBarOpen();
    const std::string genre = model_->CurrentGenre();
    const std::string active_game = model_->ActiveGameTitle();
    const auto games = model_->GetRecentlyPlayed();
    const auto bookmarks = model_->GetBookmarks();

    ClearChildren(game_bar_);
    ClearChildren(games_col_);
    ClearChildren(side_col_);

    // 1. Game Bar Overlay Panel
    auto gb_top = StackLayout::New();
    gb_top.SetOrientation(StackOrientation::HORIZONTAL);
    gb_top.SetSpacing(8.0f);
    gb_top.Add(MakeBadge(open ? "GAME BAR OPEN" : "GAME BAR HIDDEN",
                         open ? Hex(0x7C3AED) : Hex(0x475569), Hex(0xFFFFFF)));
    gb_top.Add(MakeBadge(std::to_string(model_->CurrentFps()) + " FPS",
                         Hex(0x10B981), Hex(0x0B0F17)));
    gb_top.Add(MakeBadge("INPUT " + model_->CurrentLatency(), Hex(0x38BDF8),
                         Hex(0x0B0F17)));
    gb_top.Add(MakeBadge("VRR ON · HDR10+", Hex(0x2D3554), Hex(0xE2E8F0)));
    game_bar_.Add(gb_top);

    auto gb_title = Dali::Ui::Label::New(
        ("Now Playing: " + active_game + "  ·  Genre: " + genre).c_str());
    gb_title.SetFontSize(Tokens().typography.title_sp - 2.0f);
    gb_title.SetTextColor(Hex(0xFFFFFF));
    game_bar_.Add(gb_title);

    auto genre_row = StackLayout::New();
    genre_row.SetOrientation(StackOrientation::HORIZONTAL);
    genre_row.SetSpacing(6.0f);
    for (const std::string g :
         {"auto", "fps", "rpg", "rts", "sports", "standard"}) {
      genre_row.Add(MakePill(g, genre == g, Hex(0xA78BFA), [this, g]() {
        model_->SetGameBarGenre(g);
        ScheduleRefresh();
      }));
    }
    genre_row.Add(
        MakePill(model_->IsSoundOptimizeOn() ? "Sound: ON" : "Sound: OFF",
                 model_->IsSoundOptimizeOn(), Hex(0x34D399), [this]() {
                   model_->ToggleSoundOptimize();
                   ScheduleRefresh();
                 }));
    genre_row.Add(
        MakePill(model_->IsMinimapZoomOn() ? "Minimap: ON" : "Minimap: OFF",
                 model_->IsMinimapZoomOn(), Hex(0xFBBF24), [this]() {
                   model_->ToggleMinimapZoom();
                   ScheduleRefresh();
                 }));
    game_bar_.Add(genre_row);

    // 2. Games Grid (2 columns x 3 rows)
    oneui_dali::OneUiCard games_card(
        Tokens(), "Recently Played & Bookmarks (" +
                      std::to_string(bookmarks.size()) + " ★)");
    for (size_t i = 0; i < games.size(); i += 2) {
      auto row = StackLayout::New();
      row.SetOrientation(StackOrientation::HORIZONTAL);
      row.SetSpacing(10.0f);
      row.SetRequestedWidth(MATCH_PARENT);
      for (size_t j = i; j < std::min(i + 2, games.size()); ++j) {
        const auto& g = games[j];
        auto tile = StackLayout::New();
        tile.SetOrientation(StackOrientation::VERTICAL);
        tile.SetSpacing(5.0f);
        tile.SetPadding(12.0f);
        tile.SetCornerRadius(16.0f);
        tile.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
        tile.SetBackgroundColor(g.name == active_game ? Hex(0x282E4F)
                                                      : Hex(0x1C2130));
        tile.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

        auto t_lbl =
            Dali::Ui::Label::New(((g.bookmarked ? "★ " : "") + g.name).c_str());
        t_lbl.SetFontSize(Tokens().typography.body_sp);
        t_lbl.SetTextColor(Hex(0xFFFFFF));
        tile.Add(t_lbl);

        const std::string prov =
            g.providers.empty() ? "cloud" : g.providers[0].name;
        auto sub = Dali::Ui::Label::New(
            (prov + " · " + (g.name == active_game ? "ACTIVE" : "READY"))
                .c_str());
        sub.SetFontSize(Tokens().typography.caption_sp + 1.0f);
        sub.SetTextColor(g.bookmarked ? Hex(0xFBBF24) : Hex(0x94A3B8));
        tile.Add(sub);
        row.Add(tile);
      }
      games_card.AddChild(row);
    }
    games_col_.Add(games_card.Root());

    // 3. Side Column: Connected Consoles & Subscriptions
    oneui_dali::OneUiCard con_card(Tokens(), "Connected Consoles");
    for (const auto& c : model_->GetConnectedConsoles()) {
      oneui_dali::OneUiListItem row(
          Tokens(),
          {c.detected_name, c.source_type, c.is_current ? "Current" : "Ready",
           false, false, !c.is_current, "gaming.console." + c.source_type});
      con_card.AddChild(row.Root());
    }
    side_col_.Add(con_card.Root());

    oneui_dali::OneUiCard sub_card(Tokens(), "Cloud Subscriptions");
    for (const auto& s : model_->GetSubscriptions()) {
      oneui_dali::OneUiListItem row(
          Tokens(), {s.plan_name, s.state + " · " + s.billing_period,
                     "$" + std::to_string(static_cast<int>(s.price)) + "/mo",
                     false, false, false, "gaming.sub." + s.id});
      sub_card.AddChild(row.Root());
    }
    side_col_.Add(sub_card.Root());

    scaffold_->SetSubtitle(
        "Active: " + active_game + "  |  Genre: " + genre +
        "  |  Bookmarks: " + std::to_string(bookmarks.size()) +
        "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"gaming.gamebar.panel",
                             "",
                             "Overlay",
                             "Game Bar overlay with FPS, latency, and genre",
                             {24, 96, 976, 130},
                             {24, 96, 976, 130},
                             true,
                             true,
                             genre,
                             "toolbar",
                             open ? "open" : "closed",
                             ""});
    ViewRegistry().Register({"gaming.games.grid",
                             "",
                             "Grid",
                             "Recently played games and bookmarks",
                             {24, 240, 580, 320},
                             {24, 240, 580, 320},
                             false,
                             true,
                             active_game,
                             "list",
                             std::to_string(games.size()),
                             ""});
    ViewRegistry().Register(
        {"gaming.consoles.list",
         "",
         "List",
         "Connected gaming consoles",
         {620, 240, 380, 180},
         {620, 240, 380, 180},
         false,
         true,
         "Consoles",
         "list",
         std::to_string(model_->GetConnectedConsoles().size()),
         ""});
  }

  std::unique_ptr<gaming_domain::GamingModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout game_bar_;
  StackLayout split_row_;
  StackLayout games_col_;
  StackLayout side_col_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  GamingUiApp app(argc, argv);
  return app.Run();
}
