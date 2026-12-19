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
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/music_model.h"
#include "oneui_dali/components.h"
#include "provider/music_fg_provider.h"
#include "provider/music_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.music";
constexpr const char* kLogTag = "DALI_MUSIC_UI";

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

std::string FmtTime(int sec) {
  if (sec < 0) sec = 0;
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%d:%02d", sec / 60, sec % 60);
  return buf;
}

std::string JoinArtists(const std::vector<std::string>& a) {
  std::ostringstream oss;
  for (size_t i = 0; i < a.size(); ++i) {
    if (i > 0) oss << ", ";
    oss << a[i];
  }
  return oss.str();
}

class MusicUiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {
 public:
  MusicUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~MusicUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<music_domain::MusicModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed MusicModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Samsung Music", "Queue, Playlists, Library & Podcasts");

    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(8.0f);
    scaffold_->AddActionControl(tab_bar_);

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    hero_col_ = StackLayout::New();
    hero_col_.SetOrientation(StackOrientation::VERTICAL);
    hero_col_.SetSpacing(12.0f);
    hero_col_.SetRequestedWidth(MATCH_PARENT);
    hero_col_.SetRequestedHeight(WRAP_CONTENT);
    hero_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.05f));

    list_col_ = StackLayout::New();
    list_col_.SetOrientation(StackOrientation::VERTICAL);
    list_col_.SetSpacing(10.0f);
    list_col_.SetRequestedWidth(MATCH_PARENT);
    list_col_.SetRequestedHeight(WRAP_CONTENT);
    list_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.35f));

    split_row_.Add(hero_col_);
    split_row_.Add(list_col_);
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
          set->Keep(std::make_unique<music_domain::MusicModel>(worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(
              std::make_shared<music_domain::MusicViewFactory>(ViewRegistry()));
      set->Keep(std::make_unique<rpc_port::implmusic::stub::TizenActionMusic>())
          .Listen(std::make_shared<music_domain::MusicFgFactory>(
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
               "External StateStore update detected; refreshing Music UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    MusicUiApp* self;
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
    btn.SetPadding(11.0f, 11.0f, 6.0f, 6.0f);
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
        {"queue", "Queue"},
        {"playlists", "Playlists"},
        {"library", "Library"},
        {"podcasts", "Podcasts"},
    };
    for (const auto& [id, lbl] : tabs) {
      tab_bar_.Add(
          MakePill(lbl, active_tab_ == id, Hex(0x6366F1), [this, id]() {
            active_tab_ = id;
            ScheduleRefresh();
          }));
    }
  }

  void BuildHero(const std::optional<music_domain::TrackItem>& cur_track,
                 const std::optional<music_domain::StationItem>& cur_station,
                 const music_domain::PlaybackState& st) {
    ClearChildren(hero_col_);
    auto card = StackLayout::New();
    card.SetOrientation(StackOrientation::VERTICAL);
    card.SetSpacing(12.0f);
    card.SetPadding(20.0f);
    card.SetRequestedWidth(MATCH_PARENT);
    card.SetCornerRadius(24.0f);
    card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    card.SetBackgroundColor(Col(Tokens().colors.surface));
    card.SetProperty(Dali::Actor::Property::NAME, "music.now_playing");

    // Album Art Banner
    auto art = StackLayout::New();
    art.SetOrientation(StackOrientation::VERTICAL);
    art.SetSpacing(6.0f);
    art.SetPadding(18.0f);
    art.SetRequestedWidth(MATCH_PARENT);
    art.SetRequestedHeight(156.0f);
    art.SetCornerRadius(20.0f);
    art.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    art.SetBackgroundColor(Hex(cur_track ? cur_track->accent_hex : 0x4F46E5));

    auto status_badge = Dali::Ui::Label::New(
        (cur_station
             ? "◉ LIVE STATION"
             : (st.status == "playing"
                    ? "▶ NOW PLAYING"
                    : (st.status == "paused" ? "⏸ PAUSED" : "■ STOPPED"))));
    status_badge.SetFontSize(11.0f);
    status_badge.SetTextColor(Hex(0xFFFFFF, 0.88f));
    art.Add(status_badge);

    const std::string title =
        cur_track ? cur_track->title
                  : (cur_station ? cur_station->name : "Nothing playing");
    const std::string artist =
        cur_track ? (JoinArtists(cur_track->artists) + "  ·  " +
                     cur_track->album_title)
                  : (cur_station ? ("Seed: " + cur_station->seed) : "");

    auto t_lbl = Dali::Ui::Label::New(title.c_str());
    t_lbl.SetFontSize(Tokens().typography.title_sp);
    t_lbl.SetTextColor(Hex(0xFFFFFF));
    art.Add(t_lbl);

    auto a_lbl = Dali::Ui::Label::New(artist.c_str());
    a_lbl.SetFontSize(Tokens().typography.body_sp);
    a_lbl.SetTextColor(Hex(0xFFFFFF, 0.90f));
    art.Add(a_lbl);

    auto ctx_lbl = Dali::Ui::Label::New(
        ("Source: " + st.context_title + " (" + st.context_type + ")").c_str());
    ctx_lbl.SetFontSize(11.0f);
    ctx_lbl.SetTextColor(Hex(0xFFFFFF, 0.78f));
    art.Add(ctx_lbl);
    card.Add(art);

    // High-contrast opaque track/fill meter (WCAG AA on the dark card).
    const int dur = (cur_track && cur_track->running_time_sec > 0)
                        ? cur_track->running_time_sec
                        : 240;
    const float pct =
        std::min(1.0f, std::max(0.0f, static_cast<float>(st.position_sec) /
                                          static_cast<float>(dur)));
    oneui_dali::OneUiMeterBar bar(pct, oneui_dali::DarkMediaMeterPalette(
                                           oneui_dali::MeterAccent::kIndigo));
    card.Add(bar.Root());

    auto time_row = StackLayout::New();
    time_row.SetOrientation(StackOrientation::HORIZONTAL);
    time_row.SetRequestedWidth(MATCH_PARENT);
    auto tl = Dali::Ui::Label::New(FmtTime(st.position_sec).c_str());
    tl.SetFontSize(12.0f);
    tl.SetTextColor(Hex(0xCBD5E1));
    tl.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    time_row.Add(tl);
    auto tr = Dali::Ui::Label::New(FmtTime(dur).c_str());
    tr.SetFontSize(12.0f);
    tr.SetTextColor(Hex(0xCBD5E1));
    time_row.Add(tr);
    card.Add(time_row);

    // Primary transport controls
    auto row1 = StackLayout::New();
    row1.SetOrientation(StackOrientation::HORIZONTAL);
    row1.SetSpacing(8.0f);
    row1.Add(MakePill("Prev", false, Hex(0x6366F1), [this]() {
      model_->Control("item_previous");
      ScheduleRefresh();
    }));
    const bool playing = (st.status == "playing");
    row1.Add(MakePill(playing ? "Pause" : "Play", true, Hex(0x6366F1),
                      [this, playing]() {
                        model_->Control(playing ? "pause" : "play");
                        ScheduleRefresh();
                      }));
    row1.Add(MakePill("Next", false, Hex(0x6366F1), [this]() {
      model_->Control("item_next");
      ScheduleRefresh();
    }));
    if (cur_track) {
      const bool liked = (cur_track->affinity == "liked");
      row1.Add(MakePill(liked ? "Liked ★" : "Like", liked, Hex(0xEC4899),
                        [this, cur_track, liked]() {
                          model_->SetAffinity(cur_track->id, cur_track->title,
                                              liked ? "unset" : "liked");
                          ScheduleRefresh();
                        }));
    }
    card.Add(row1);

    // Shuffle / Repeat / Mode toggles
    auto row2 = StackLayout::New();
    row2.SetOrientation(StackOrientation::HORIZONTAL);
    row2.SetSpacing(8.0f);
    row2.Add(MakePill("Shuffle: " + st.shuffle, st.shuffle == "on",
                      Hex(0x10B981), [this, st]() {
                        model_->SetPlaybackState(
                            st.shuffle == "on" ? "off" : "on", std::nullopt,
                            std::nullopt);
                        ScheduleRefresh();
                      }));
    row2.Add(MakePill(
        "Repeat: " + st.repeat, st.repeat != "off", Hex(0xF59E0B),
        [this, st]() {
          const std::string next =
              st.repeat == "off" ? "all" : (st.repeat == "all" ? "one" : "off");
          model_->SetPlaybackState(std::nullopt, next, std::nullopt);
          ScheduleRefresh();
        }));
    card.Add(row2);
    hero_col_.Add(card);

    // Radio Stations card
    oneui_dali::OneUiCard stn_card(Tokens(), "Live & Seeded Stations");
    for (const auto& s : model_->ListStations()) {
      auto r = StackLayout::New();
      r.SetOrientation(StackOrientation::HORIZONTAL);
      r.SetSpacing(8.0f);
      r.SetPadding(6.0f);
      r.SetRequestedWidth(MATCH_PARENT);
      auto lbl = Dali::Ui::Label::New(
          (s.name + (s.is_live ? "  ·  LIVE" : "  ·  " + s.seed)).c_str());
      lbl.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      lbl.SetTextColor(Hex(0xE2E8F0));
      lbl.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      r.Add(lbl);
      r.Add(MakePill("Tune", false, Hex(0x6366F1), [this, s]() {
        model_->StartStation(s);
        ScheduleRefresh();
      }));
      stn_card.AddChild(r);
    }
    hero_col_.Add(stn_card.Root());
  }

  void BuildTrackRow(oneui_dali::OneUiCard& card,
                     const music_domain::TrackItem& t,
                     const std::string& cur_id) {
    const bool active = (t.id == cur_id);
    auto row = StackLayout::New();
    row.SetOrientation(StackOrientation::HORIZONTAL);
    row.SetSpacing(10.0f);
    row.SetPadding(10.0f);
    row.SetRequestedWidth(MATCH_PARENT);
    row.SetBackgroundColor(active ? Hex(0x312E81)
                                  : Col(Tokens().colors.surface_variant));
    row.SetCornerRadius(16.0f);
    row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);

    auto tcol = StackLayout::New();
    tcol.SetOrientation(StackOrientation::VERTICAL);
    tcol.SetSpacing(2.0f);
    tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    auto ttl = Dali::Ui::Label::New(
        ((t.affinity == "liked" ? "★ " : "") + t.title).c_str());
    ttl.SetFontSize(Tokens().typography.body_sp);
    ttl.SetTextColor(Hex(0xFFFFFF));
    tcol.Add(ttl);
    auto sub = Dali::Ui::Label::New(
        (JoinArtists(t.artists) + "  ·  " + FmtTime(t.running_time_sec))
            .c_str());
    sub.SetFontSize(11.0f);
    sub.SetTextColor(Hex(0x94A3B8));
    tcol.Add(sub);
    row.Add(tcol);
    row.Add(MakePill(active ? "Playing" : "Play", active, Hex(0x6366F1),
                     [this, t]() {
                       model_->PlayTrack(t.id, t.title);
                       ScheduleRefresh();
                     }));
    card.AddChild(row);
  }

  void BuildList(const std::string& cur_id) {
    ClearChildren(list_col_);
    if (active_tab_ == "playlists") {
      for (const auto& pl : model_->ListPlaylists()) {
        oneui_dali::OneUiCard pcard(
            Tokens(),
            pl.title + " (" + std::to_string(pl.track_count) + " tracks)");
        for (const auto& t : model_->GetPlaylistTracks(pl.id)) {
          BuildTrackRow(pcard, t, cur_id);
        }
        list_col_.Add(pcard.Root());
      }
      return;
    }

    if (active_tab_ == "podcasts") {
      for (const auto& sh : model_->ListPodcasts()) {
        oneui_dali::OneUiCard pcard(Tokens(),
                                    sh.title + "  ·  " + sh.publisher);
        for (const auto& ep : model_->GetPodcastEpisodes(sh.id)) {
          oneui_dali::OneUiListItem row(
              Tokens(), {ep.title, ep.release_date + " · " + ep.play_state,
                         FmtTime(ep.running_time_sec), false, false, false,
                         "music.ep." + ep.id});
          pcard.AddChild(row.Root());
        }
        list_col_.Add(pcard.Root());
      }
      return;
    }

    const bool is_lib = (active_tab_ == "library");
    const auto tracks =
        is_lib ? model_->ListTracks(true) : model_->GetQueue(20);
    oneui_dali::OneUiCard qcard(Tokens(),
                                (is_lib ? "My Library (" : "Up Next Queue (") +
                                    std::to_string(tracks.size()) + ")");
    for (const auto& t : tracks) {
      BuildTrackRow(qcard, t, cur_id);
    }
    list_col_.Add(qcard.Root());
  }

  void RefreshContent() {
    if (!model_ || !hero_col_ || !list_col_) return;
    RebuildTabs();
    const auto st = model_->GetPlaybackState();
    const auto tr = model_->GetCurrentTrack();
    const auto sn = model_->GetCurrentStation();
    BuildHero(tr, sn, st);
    BuildList(tr ? tr->id : "");

    scaffold_->SetSubtitle(
        "Playing: " + (tr ? tr->title : (sn ? sn->name : "None")) + "  |  " +
        st.status + "  |  Queue: " + std::to_string(model_->GetQueue().size()) +
        "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"music.now_playing",
                             "",
                             "Player",
                             "Now playing card with progress bar and controls",
                             {24, 96, 420, 400},
                             {24, 96, 420, 400},
                             true,
                             true,
                             tr ? tr->title : (sn ? sn->name : "None"),
                             "media",
                             st.status,
                             ""});
    ViewRegistry().Register({"music.list.panel",
                             "",
                             "List",
                             "Queue, playlists, library, and podcasts list",
                             {460, 96, 540, 520},
                             {460, 96, 540, 520},
                             false,
                             true,
                             active_tab_,
                             "list",
                             std::to_string(model_->GetQueue().size()),
                             ""});
  }

  std::unique_ptr<music_domain::MusicModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_bar_;
  StackLayout split_row_;
  StackLayout hero_col_;
  StackLayout list_col_;
  std::string active_tab_ = "queue";
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  MusicUiApp app(argc, argv);
  return app.Run();
}
