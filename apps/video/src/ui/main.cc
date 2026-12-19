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
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/video_model.h"
#include "oneui_dali/components.h"
#include "provider/video_fg_provider.h"
#include "provider/video_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.video";
constexpr const char* kLogTag = "DALI_VIDEO_UI";

using Dali::Ui::CornerRadiusPolicy;
using Dali::Ui::GridLayout;
using Dali::Ui::GridLayoutParams;
using Dali::Ui::GridLength;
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

std::string FmtTime(int sec) {
  if (sec < 0) sec = 0;
  const int h = sec / 3600;
  const int m = (sec % 3600) / 60;
  const int s = sec % 60;
  char buf[32];
  if (h > 0) {
    std::snprintf(buf, sizeof(buf), "%d:%02d:%02d", h, m, s);
  } else {
    std::snprintf(buf, sizeof(buf), "%02d:%02d", m, s);
  }
  return buf;
}

class VideoUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  VideoUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~VideoUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<video_domain::VideoModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed VideoModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Samsung Video", "VOD, Series & Local Player");

    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(8.0f);
    scaffold_->AddActionControl(tab_bar_);

    player_container_ = StackLayout::New();
    player_container_.SetOrientation(StackOrientation::VERTICAL);
    player_container_.SetRequestedWidth(MATCH_PARENT);
    player_container_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(player_container_);

    body_container_ = StackLayout::New();
    body_container_.SetOrientation(StackOrientation::VERTICAL);
    body_container_.SetSpacing(10.0f);
    body_container_.SetRequestedWidth(MATCH_PARENT);
    body_container_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(body_container_);

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(window, nullptr);

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok = InstallTidlBindings([this](action_common::StateStore&
                                                         worker_store) {
      auto set = std::make_shared<action_common::TidlBindingSet>();
      auto& model =
          set->Keep(std::make_unique<video_domain::VideoModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(
              std::make_shared<video_domain::VideoViewFactory>(ViewRegistry()));
      set->Keep(std::make_unique<rpc_port::implvideo::stub::TizenActionVideo>())
          .Listen(std::make_shared<video_domain::VideoFgFactory>(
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
               "External StateStore update detected; refreshing Video UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    VideoUiApp* self;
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
    btn.SetTextColor(active ? Hex(0xFFFFFF) : Col(Tokens().colors.on_surface));
    btn.SetProperty(Dali::Actor::Property::NAME, label.c_str());
    btn.ClickedSignal().Connect(
        this, [on_click, label](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick(label);
          if (on_click) on_click();
        });
    return btn;
  }

  void RebuildTabs() {
    ClearChildren(tab_bar_);
    const std::vector<std::pair<std::string, std::string>> tabs = {
        {"browse", "Browse"},
        {"series", "Series"},
        {"watchlist", "Watchlist"},
        {"details", "Details"},
    };
    for (const auto& [id, lbl] : tabs) {
      tab_bar_.Add(
          MakePill(lbl, active_tab_ == id, Hex(0x0381FE), [this, id]() {
            active_tab_ = id;
            ScheduleRefresh();
          }));
    }
  }

  void BuildPlayerCard(const std::optional<video_domain::VideoItem>& cur,
                       const video_domain::PlaybackState& st) {
    ClearChildren(player_container_);
    auto card = StackLayout::New();
    card.SetOrientation(StackOrientation::VERTICAL);
    card.SetSpacing(10.0f);
    card.SetPadding(18.0f);
    card.SetRequestedWidth(MATCH_PARENT);
    card.SetCornerRadius(24.0f);
    card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    card.SetBackgroundColor(Hex(cur ? cur->accent_hex : 0x1E3A5F));
    card.SetProperty(Dali::Actor::Property::NAME, "video.player.hero");

    auto top = StackLayout::New();
    top.SetOrientation(StackOrientation::HORIZONTAL);
    top.SetSpacing(8.0f);
    auto badge = Dali::Ui::Label::New(
        (st.status == "playing"
             ? "▶ PLAYING"
             : (st.status == "paused" ? "⏸ PAUSED" : "■ STOPPED")));
    badge.SetFontSize(11.0f);
    badge.SetTextColor(Hex(0xFFFFFF));
    top.Add(badge);

    if (cur) {
      auto meta = Dali::Ui::Label::New(
          ("  ·  " + cur->source_type + "  ·  " + cur->provider +
           "  ·  Speed " + st.speed +
           "x  ·  CC: " + (st.subtitle_enabled ? st.subtitle_lang : "OFF"))
              .c_str());
      meta.SetFontSize(11.0f);
      meta.SetTextColor(Hex(0xDCE7F3));
      top.Add(meta);
    }
    card.Add(top);

    auto title =
        Dali::Ui::Label::New(cur ? cur->title.c_str() : "Nothing playing");
    title.SetFontSize(Tokens().typography.title_sp);
    title.SetTextColor(Hex(0xFFFFFF));
    card.Add(title);

    if (cur && !cur->synopsis.empty()) {
      auto syn = Dali::Ui::Label::New(cur->synopsis.c_str());
      syn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      syn.SetTextColor(Hex(0xE2E8F0));
      card.Add(syn);
    }

    const int dur =
        (cur && cur->running_time_sec > 0) ? cur->running_time_sec : 3600;
    const float pct =
        std::min(1.0f, std::max(0.0f, static_cast<float>(st.position_sec) /
                                          static_cast<float>(dur)));
    // High-contrast opaque track/fill meter (WCAG AA on the dark card).
    oneui_dali::OneUiMeterBar bar(
        pct, oneui_dali::DarkMediaMeterPalette(oneui_dali::MeterAccent::kSky));
    card.Add(bar.Root());

    auto time_row = StackLayout::New();
    time_row.SetOrientation(StackOrientation::HORIZONTAL);
    time_row.SetRequestedWidth(MATCH_PARENT);
    auto tleft = Dali::Ui::Label::New(FmtTime(st.position_sec).c_str());
    tleft.SetFontSize(12.0f);
    tleft.SetTextColor(Hex(0xE2E8F0));
    tleft.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    time_row.Add(tleft);
    auto tright = Dali::Ui::Label::New(FmtTime(dur).c_str());
    tright.SetFontSize(12.0f);
    tright.SetTextColor(Hex(0xE2E8F0));
    time_row.Add(tright);
    card.Add(time_row);

    auto ctrls = StackLayout::New();
    ctrls.SetOrientation(StackOrientation::HORIZONTAL);
    ctrls.SetSpacing(8.0f);
    ctrls.Add(MakePill("Prev", false, Hex(0x0381FE), [this]() {
      model_->Control("item_previous");
      ScheduleRefresh();
    }));
    const bool playing = (st.status == "playing");
    ctrls.Add(MakePill(playing ? "Pause" : "Play", true, Hex(0x0381FE),
                       [this, playing]() {
                         model_->Control(playing ? "pause" : "play");
                         ScheduleRefresh();
                       }));
    ctrls.Add(MakePill("Stop", false, Hex(0xDB332A), [this]() {
      model_->Control("stop");
      ScheduleRefresh();
    }));
    ctrls.Add(MakePill("Next", false, Hex(0x0381FE), [this]() {
      model_->Control("item_next");
      ScheduleRefresh();
    }));
    ctrls.Add(MakePill("+30s", false, Hex(0x0381FE), [this]() {
      model_->Control("skip_forward", 30);
      ScheduleRefresh();
    }));
    ctrls.Add(MakePill(st.subtitle_enabled ? "CC: ON" : "CC: OFF",
                       st.subtitle_enabled, Hex(0x1D9A55), [this, st]() {
                         model_->SetSubtitle(!st.subtitle_enabled,
                                             st.subtitle_lang);
                         ScheduleRefresh();
                       }));
    ctrls.Add(MakePill(
        "Speed " + st.speed + "x", st.speed != "1.0", Hex(0xF59E0B),
        [this, st]() {
          const std::string next =
              st.speed == "1.0" ? "1.25" : (st.speed == "1.25" ? "1.5" : "1.0");
          model_->SetPlaybackState(std::nullopt, std::nullopt, next);
          ScheduleRefresh();
        }));
    card.Add(ctrls);
    player_container_.Add(card);
  }

  void BuildBody(const std::optional<video_domain::VideoItem>& cur) {
    ClearChildren(body_container_);
    if (active_tab_ == "series") {
      for (const auto& sr : model_->ListSeries()) {
        oneui_dali::OneUiCard scard(
            Tokens(), sr.title + " (" + std::to_string(sr.episode_count) +
                          " eps · " + sr.release_date + ")");
        for (const auto& ep : model_->GetSeriesEpisodes(sr.id)) {
          auto row = StackLayout::New();
          row.SetOrientation(StackOrientation::HORIZONTAL);
          row.SetSpacing(10.0f);
          row.SetPadding(8.0f);
          row.SetRequestedWidth(MATCH_PARENT);
          auto tcol = StackLayout::New();
          tcol.SetOrientation(StackOrientation::VERTICAL);
          tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
          auto t = Dali::Ui::Label::New(
              ("S" + std::to_string(ep.season_number) + "E" +
               std::to_string(ep.episode_number) + " · " + ep.title)
                  .c_str());
          t.SetFontSize(Tokens().typography.body_sp);
          t.SetTextColor(Hex(0xFFFFFF));
          tcol.Add(t);
          auto s = Dali::Ui::Label::New(ep.synopsis.c_str());
          s.SetFontSize(11.0f);
          s.SetTextColor(Hex(0x9FB3C8));
          tcol.Add(s);
          row.Add(tcol);
          row.Add(MakePill("Play", true, Hex(0x0381FE), [this, ep]() {
            model_->PlayItem(ep.id, ep.title, "episode");
            ScheduleRefresh();
          }));
          scard.AddChild(row);
        }
        body_container_.Add(scard.Root());
      }
      return;
    }

    if (active_tab_ == "details" && cur) {
      oneui_dali::OneUiCard dcard(Tokens(), "Details — " + cur->title);
      oneui_dali::OneUiListItem d1(
          Tokens(),
          {"Format", cur->content_type + " / " + cur->source_type,
           cur->provider, false, false, false, "video.detail.format"});
      dcard.AddChild(d1.Root());
      oneui_dali::OneUiListItem d2(
          Tokens(),
          {"Rating & Score",
           "Age: " + cur->age_rating +
               "  ·  Score: " + std::to_string(cur->score).substr(0, 3),
           cur->release_date, false, false, false, "video.detail.rating"});
      dcard.AddChild(d2.Root());
      if (!cur->synopsis.empty()) {
        auto syn = Dali::Ui::Label::New(cur->synopsis.c_str());
        syn.SetFontSize(Tokens().typography.body_sp);
        syn.SetTextColor(Hex(0xDCE7F3));
        dcard.AddChild(syn);
      }
      dcard.AddChild(
          MakePill(cur->in_watchlist ? "Remove Watchlist" : "Add to Watchlist",
                   cur->in_watchlist, Hex(0x1D9A55), [this, v = *cur]() {
                     if (v.in_watchlist) {
                       model_->RemoveFromWatchlist(v.id, v.title);
                     } else {
                       model_->AddToWatchlist(v.id, v.title);
                     }
                     ScheduleRefresh();
                   }));
      body_container_.Add(dcard.Root());
      return;
    }

    const auto items = (active_tab_ == "watchlist") ? model_->WatchlistVideos()
                                                    : model_->ListVideos();
    auto hdr = Dali::Ui::Label::New(
        (active_tab_ == "watchlist"
             ? "My Watchlist (" + std::to_string(items.size()) + ")"
             : "Movies, Episodes & Live (" + std::to_string(items.size()) + ")")
            .c_str());
    hdr.SetFontSize(Tokens().typography.body_sp + 1.0f);
    hdr.SetTextColor(Hex(0xFFFFFF));
    body_container_.Add(hdr);

    auto grid = GridLayout::New();
    grid.SetRequestedWidth(MATCH_PARENT);
    grid.SetRequestedHeight(WRAP_CONTENT);
    grid.SetColumnSpacing(10.0f);
    grid.SetRowSpacing(10.0f);
    constexpr int kCols = 3;
    for (int c = 0; c < kCols; ++c) {
      grid.AddColumnDefinition(GridLength::Star(1.0f));
    }
    const int rows =
        std::max(1, static_cast<int>((items.size() + kCols - 1) / kCols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(122.0f));
    }
    for (size_t i = 0; i < items.size(); ++i) {
      const auto& v = items[i];
      const bool selected = cur && (cur->id == v.id);
      auto tile = StackLayout::New();
      tile.SetOrientation(StackOrientation::VERTICAL);
      tile.SetSpacing(4.0f);
      tile.SetPadding(10.0f);
      tile.SetBackgroundColor(selected ? Hex(0x1D4ED8, 0.35f)
                                       : Col(Tokens().colors.surface));
      tile.SetCornerRadius(18.0f);
      tile.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      tile.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / kCols))
                               .SetColumn(static_cast<uint32_t>(i % kCols)));

      auto bar = StackLayout::New();
      bar.SetOrientation(StackOrientation::HORIZONTAL);
      bar.SetPadding(6.0f, 6.0f, 4.0f, 4.0f);
      bar.SetCornerRadius(8.0f);
      bar.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      bar.SetBackgroundColor(Hex(v.accent_hex));
      auto btxt = Dali::Ui::Label::New(
          ((v.in_watchlist ? "★ " : "") + v.content_type + " · " + v.provider)
              .c_str());
      btxt.SetFontSize(10.0f);
      btxt.SetTextColor(Hex(0xFFFFFF));
      bar.Add(btxt);
      tile.Add(bar);

      auto tbtn = Dali::Ui::TextButton::New(v.title.c_str());
      tbtn.SetFontSize(Tokens().typography.body_sp);
      tbtn.SetPadding(0.0f);
      tbtn.SetHorizontalAlignment(LayoutAlignment::START);
      tbtn.SetRequestedWidth(MATCH_PARENT);
      tbtn.SetRequestedHeight(24.0f);
      tbtn.SetBackgroundColor(UiColor(0.0f, 0.0f, 0.0f, 0.0f));
      tbtn.SetTextColor(Hex(0xFFFFFF));
      tbtn.ClickedSignal().Connect(
          this, [this, v](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiClick("video." + v.id);
            model_->PlayItem(v.id, v.title, v.content_type);
            ScheduleRefresh();
          });
      tile.Add(tbtn);

      auto sub = Dali::Ui::Label::New(
          ((v.running_time_sec > 0 ? FmtTime(v.running_time_sec) : "LIVE") +
           "  ·  " + (v.genres.empty() ? v.source_type : v.genres[0]))
              .c_str());
      sub.SetFontSize(11.0f);
      sub.SetTextColor(Hex(0x9FB3C8));
      tile.Add(sub);
      grid.Add(tile);
    }
    body_container_.Add(grid);
  }

  void RefreshContent() {
    if (!model_ || !player_container_ || !body_container_) return;
    RebuildTabs();
    const auto st = model_->GetPlaybackState();
    const auto cur = model_->GetCurrentVideo();
    BuildPlayerCard(cur, st);
    BuildBody(cur);

    scaffold_->SetSubtitle(
        "Playing: " + (cur ? cur->title : "None") + "  |  " + st.status +
        "  |  Watchlist: " + std::to_string(model_->WatchlistVideos().size()) +
        "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"video.player.hero",
                             "",
                             "Player",
                             "Now playing video player card with progress bar",
                             {24, 96, 976, 190},
                             {24, 96, 976, 190},
                             true,
                             true,
                             cur ? cur->title : "None",
                             "media",
                             st.status,
                             ""});
    ViewRegistry().Register({"video.catalog.grid",
                             "",
                             "Grid",
                             "Video library, series, and watchlist browser",
                             {24, 300, 976, 380},
                             {24, 300, 976, 380},
                             false,
                             true,
                             active_tab_,
                             "grid",
                             std::to_string(model_->ListVideos().size()),
                             ""});
  }

  std::unique_ptr<video_domain::VideoModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_bar_;
  StackLayout player_container_;
  StackLayout body_container_;
  std::string active_tab_ = "browse";
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  VideoUiApp app(argc, argv);
  return app.Run();
}
