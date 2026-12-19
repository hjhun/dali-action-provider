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

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/broadcast_model.h"
#include "oneui_dali/components.h"
#include "provider/broadcast_fg_provider.h"
#include "provider/broadcast_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.broadcast";
constexpr const char* kLogTag = "DALI_BROADCAST_UI";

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

std::string FmtCh(const broadcast_domain::ChannelItem& c) {
  return c.minor > 0 ? (std::to_string(c.major) + "-" + std::to_string(c.minor))
                     : std::to_string(c.major);
}

class BroadcastUiApp final : public action_common::OneUiAppBase,
                             public Dali::ConnectionTracker {
 public:
  BroadcastUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~BroadcastUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<broadcast_domain::BroadcastModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed BroadcastModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Live TV", "Broadcast Channels, EPG & PVR");

    tab_bar_ = StackLayout::New();
    tab_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_bar_.SetSpacing(6.0f);
    scaffold_->AddActionControl(tab_bar_);

    banner_container_ = StackLayout::New();
    banner_container_.SetOrientation(StackOrientation::VERTICAL);
    banner_container_.SetRequestedWidth(MATCH_PARENT);
    banner_container_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(banner_container_);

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
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<broadcast_domain::BroadcastModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<broadcast_domain::BroadcastViewFactory>(
                  ViewRegistry()));
          set->Keep(std::make_unique<
                        rpc_port::implbroadcast::stub::TizenActionBroadcast>())
              .Listen(std::make_shared<broadcast_domain::BroadcastFgFactory>(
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

  void OnExternalStateChanged() override {
    dlog_print(DLOG_INFO, kLogTag,
               "External StateStore update detected; refreshing Broadcast UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    BroadcastUiApp* self;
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
    btn.SetFontSize(Tokens().typography.caption_sp + 0.5f);
    btn.SetPadding(10.0f, 10.0f, 6.0f, 6.0f);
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
        {"epg", "Channels & EPG"},
        {"favorites", "Favorites"},
        {"reservations", "Reservations"},
        {"deleted", "Deleted"},
    };
    for (const auto& [id, lbl] : tabs) {
      tab_bar_.Add(
          MakePill(lbl, active_tab_ == id, Hex(0x0381FE), [this, id]() {
            active_tab_ = id;
            ScheduleRefresh();
          }));
    }
  }

  void BuildBanner(const std::optional<broadcast_domain::ChannelItem>& ch,
                   const std::optional<broadcast_domain::ProgramItem>& prog,
                   const broadcast_domain::PvrState& pvr) {
    ClearChildren(banner_container_);
    const auto src = model_->GetCurrentSource();

    auto card = StackLayout::New();
    card.SetOrientation(StackOrientation::VERTICAL);
    card.SetSpacing(10.0f);
    card.SetPadding(18.0f);
    card.SetRequestedWidth(MATCH_PARENT);
    card.SetCornerRadius(24.0f);
    card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    card.SetBackgroundColor(pvr.recording ? Hex(0x4A1D24) : Hex(0x162A44));
    card.SetProperty(Dali::Actor::Property::NAME, "broadcast.now_playing");

    auto badge_row = StackLayout::New();
    badge_row.SetOrientation(StackOrientation::HORIZONTAL);
    badge_row.SetSpacing(8.0f);

    auto live = Dali::Ui::Label::New((pvr.recording ? "● REC  " : "● LIVE  "));
    live.SetFontSize(12.0f);
    live.SetTextColor(pvr.recording ? Hex(0xF87171) : Hex(0x34D399));
    badge_row.Add(live);

    auto src_lbl = Dali::Ui::Label::New(
        ("Source: " + (src ? src->detected_name : "Antenna DTV") +
         (pvr.timeshift ? "  ·  TIMESHIFT ON" : "") +
         "  ·  PVR: " + pvr.playback_status)
            .c_str());
    src_lbl.SetFontSize(12.0f);
    src_lbl.SetTextColor(Hex(0xCBD5E1));
    badge_row.Add(src_lbl);
    card.Add(badge_row);

    const std::string ch_title =
        ch ? ("CH " + FmtCh(*ch) + "   " + ch->name) : "No Channel";
    auto title = Dali::Ui::Label::New(ch_title.c_str());
    title.SetFontSize(Tokens().typography.title_sp);
    title.SetTextColor(Hex(0xFFFFFF));
    card.Add(title);

    auto prog_lbl =
        Dali::Ui::Label::New((prog ? (prog->title + "  ·  " + prog->genre +
                                      "  ·  " + prog->description)
                                   : std::string("No live program information"))
                                 .c_str());
    prog_lbl.SetFontSize(Tokens().typography.body_sp);
    prog_lbl.SetTextColor(Hex(0xDCE7F3));
    card.Add(prog_lbl);

    auto ctrls = StackLayout::New();
    ctrls.SetOrientation(StackOrientation::HORIZONTAL);
    ctrls.SetSpacing(8.0f);
    ctrls.Add(MakePill("CH -", false, Hex(0x0381FE), [this]() {
      model_->LowerChannel();
      ScheduleRefresh();
    }));
    ctrls.Add(MakePill("CH +", false, Hex(0x0381FE), [this]() {
      model_->RaiseChannel();
      ScheduleRefresh();
    }));
    ctrls.Add(MakePill("Prev CH", false, Hex(0x0381FE), [this]() {
      model_->TunePreviousChannel();
      ScheduleRefresh();
    }));
    ctrls.Add(MakePill(pvr.recording ? "Stop REC" : "REC", pvr.recording,
                       Hex(0xDC2626), [this, ch, pvr]() {
                         if (pvr.recording) {
                           model_->StopPvrRecording();
                         } else if (ch) {
                           model_->StartPvrRecording(ch->major, ch->minor,
                                                     ch->name);
                         }
                         ScheduleRefresh();
                       }));
    ctrls.Add(MakePill(pvr.timeshift ? "Timeshift: ON" : "Timeshift",
                       pvr.timeshift, Hex(0xF59E0B), [this, pvr]() {
                         if (pvr.timeshift) {
                           model_->StopPvrTimeshift();
                         } else {
                           model_->StartPvrTimeshift();
                         }
                         ScheduleRefresh();
                       }));
    card.Add(ctrls);
    banner_container_.Add(card);
  }

  void BuildBody(const std::optional<broadcast_domain::ChannelItem>& cur) {
    ClearChildren(body_container_);
    if (active_tab_ == "favorites") {
      for (const auto& fl : model_->GetFavoriteLists()) {
        oneui_dali::OneUiCard card(
            Tokens(),
            fl.name + " (" + std::to_string(fl.channel_count) + " ch)");
        for (const auto& c : model_->GetChannelsFromFavoriteList(fl.list_id)) {
          auto r = StackLayout::New();
          r.SetOrientation(StackOrientation::HORIZONTAL);
          r.SetSpacing(8.0f);
          r.SetPadding(8.0f);
          r.SetRequestedWidth(MATCH_PARENT);
          auto lbl = Dali::Ui::Label::New(
              ("CH " + FmtCh(c) + "  " + c.name + "  ·  " + c.service_provider)
                  .c_str());
          lbl.SetFontSize(Tokens().typography.body_sp);
          lbl.SetTextColor(Hex(0xFFFFFF));
          lbl.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
          r.Add(lbl);
          r.Add(MakePill("Tune", true, Hex(0x0381FE), [this, c]() {
            model_->TuneChannel(c.major, c.minor, c.name);
            ScheduleRefresh();
          }));
          card.AddChild(r);
        }
        body_container_.Add(card.Root());
      }
      return;
    }

    if (active_tab_ == "reservations") {
      oneui_dali::OneUiCard rcard(Tokens(), "Scheduled Reservations");
      for (const auto& r : model_->GetReservations()) {
        auto row = StackLayout::New();
        row.SetOrientation(StackOrientation::HORIZONTAL);
        row.SetSpacing(8.0f);
        row.SetPadding(8.0f);
        row.SetRequestedWidth(MATCH_PARENT);
        auto tcol = StackLayout::New();
        tcol.SetOrientation(StackOrientation::VERTICAL);
        tcol.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
        auto t = Dali::Ui::Label::New(("[" + r.kind + "] " + r.program_title +
                                       " · CH " + FmtCh(r.channel) + " " +
                                       r.channel.name)
                                          .c_str());
        t.SetFontSize(Tokens().typography.body_sp);
        t.SetTextColor(Hex(0xFFFFFF));
        tcol.Add(t);
        auto s =
            Dali::Ui::Label::New((r.start_time + "  ·  " + r.repeat).c_str());
        s.SetFontSize(11.0f);
        s.SetTextColor(Hex(0x94A3B8));
        tcol.Add(s);
        row.Add(tcol);
        row.Add(MakePill("Cancel", false, Hex(0xDC2626), [this, id = r.id]() {
          model_->CancelReservation(id);
          ScheduleRefresh();
        }));
        rcard.AddChild(row);
      }
      body_container_.Add(rcard.Root());

      oneui_dali::OneUiCard pcard(Tokens(), "PVR Recordings");
      for (const auto& rec : model_->GetPvrRecordings()) {
        oneui_dali::OneUiListItem item(
            Tokens(),
            {rec.program_name,
             rec.channel_name + " · " + std::to_string(rec.size_mb) + " MB",
             rec.start_time.substr(0, 10), false, false, false,
             "broadcast.rec." + rec.program_name});
        pcard.AddChild(item.Root());
      }
      body_container_.Add(pcard.Root());
      return;
    }

    if (active_tab_ == "deleted") {
      oneui_dali::OneUiCard dcard(Tokens(), "Deleted Channels");
      const auto del = model_->GetDeletedChannels();
      if (del.empty()) {
        oneui_dali::OneUiEmptyState empty(Tokens(), "No deleted channels",
                                          "All channels are active.");
        dcard.AddChild(empty.Root());
      } else {
        for (const auto& c : del) {
          auto row = StackLayout::New();
          row.SetOrientation(StackOrientation::HORIZONTAL);
          row.SetSpacing(8.0f);
          row.SetPadding(8.0f);
          row.SetRequestedWidth(MATCH_PARENT);
          auto lbl =
              Dali::Ui::Label::New(("CH " + FmtCh(c) + "  " + c.name).c_str());
          lbl.SetFontSize(Tokens().typography.body_sp);
          lbl.SetTextColor(Hex(0xFFFFFF));
          lbl.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
          row.Add(lbl);
          row.Add(MakePill("Restore", true, Hex(0x10B981), [this, c]() {
            model_->RestoreDeletedChannels({c});
            ScheduleRefresh();
          }));
          dcard.AddChild(row);
        }
        dcard.AddChild(MakePill("Restore All", true, Hex(0x0381FE), [this]() {
          model_->RestoreAllDeletedChannels();
          ScheduleRefresh();
        }));
      }
      body_container_.Add(dcard.Root());
      return;
    }

    // Channels & EPG grid
    const auto channels = model_->ListChannels(false);
    auto hdr = Dali::Ui::Label::New(
        ("Live Channels & EPG (" + std::to_string(channels.size()) + ")")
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
        std::max(1, static_cast<int>((channels.size() + kCols - 1) / kCols));
    for (int r = 0; r < rows; ++r) {
      grid.AddRowDefinition(GridLength::Absolute(122.0f));
    }

    for (size_t i = 0; i < channels.size(); ++i) {
      const auto& c = channels[i];
      const bool tuned = cur && cur->major == c.major && cur->minor == c.minor;
      const auto progs = model_->GetPrograms(c.major, c.minor, "", 1);
      const bool fav = model_->IsChannelInFavoriteList(1, c.major, c.minor);

      auto tile = StackLayout::New();
      tile.SetOrientation(StackOrientation::VERTICAL);
      tile.SetSpacing(4.0f);
      tile.SetPadding(12.0f);
      tile.SetBackgroundColor(tuned ? Hex(0x1D4ED8, 0.35f)
                                    : Col(Tokens().colors.surface));
      tile.SetCornerRadius(18.0f);
      tile.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      tile.SetLayoutParams(GridLayoutParams::New()
                               .SetRow(static_cast<uint32_t>(i / kCols))
                               .SetColumn(static_cast<uint32_t>(i % kCols)));

      auto top = Dali::Ui::Label::New(((fav ? "★ " : "") + std::string("CH ") +
                                       FmtCh(c) + "  ·  " + c.service_provider)
                                          .c_str());
      top.SetFontSize(11.0f);
      top.SetTextColor(tuned ? Hex(0x7CC4FA) : Hex(0x94A3B8));
      tile.Add(top);

      auto tbtn = Dali::Ui::TextButton::New(c.name.c_str());
      tbtn.SetFontSize(Tokens().typography.headline_sp);
      tbtn.SetPadding(0.0f);
      tbtn.SetHorizontalAlignment(LayoutAlignment::START);
      tbtn.SetRequestedWidth(MATCH_PARENT);
      tbtn.SetRequestedHeight(26.0f);
      tbtn.SetBackgroundColor(UiColor(0.0f, 0.0f, 0.0f, 0.0f));
      tbtn.SetTextColor(Hex(0xFFFFFF));
      tbtn.ClickedSignal().Connect(
          this, [this, c](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiClick("channel." + std::to_string(c.major) + "." + std::to_string(c.minor));
            model_->TuneChannel(c.major, c.minor, c.name);
            ScheduleRefresh();
          });
      tile.Add(tbtn);

      auto p_lbl = Dali::Ui::Label::New(progs.empty() ? "No EPG data"
                                                      : progs[0].title.c_str());
      p_lbl.SetFontSize(11.0f);
      p_lbl.SetTextColor(Hex(0xCBD5E1));
      tile.Add(p_lbl);
      grid.Add(tile);
    }
    body_container_.Add(grid);

    // Compact Reservations & Recordings strip
    oneui_dali::OneUiCard sum_card(
        Tokens(),
        "Reservations (" + std::to_string(model_->GetReservations().size()) +
            ")  ·  PVR Recordings (" +
            std::to_string(model_->GetPvrRecordings().size()) +
            ")  ·  Deleted (" +
            std::to_string(model_->GetDeletedChannels().size()) + ")");
    for (const auto& r : model_->GetReservations()) {
      oneui_dali::OneUiListItem it(
          Tokens(),
          {r.program_title,
           "CH " + FmtCh(r.channel) + " " + r.channel.name + " · " + r.kind,
           r.repeat, false, false, false, "broadcast.res." + r.id});
      sum_card.AddChild(it.Root());
    }
    body_container_.Add(sum_card.Root());
  }

  void RefreshContent() {
    if (!model_ || !banner_container_ || !body_container_) return;
    RebuildTabs();
    const auto cur = model_->GetCurrentChannel();
    const auto prog = model_->GetCurrentProgram();
    const auto pvr = model_->GetPvrState();
    BuildBanner(cur, prog, pvr);
    BuildBody(cur);

    scaffold_->SetSubtitle("CH " +
                           (cur ? FmtCh(*cur) + " " + cur->name : "None") +
                           "  |  " + (prog ? prog->title : "Live") +
                           "  |  REC: " + (pvr.recording ? "ON" : "OFF") +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"broadcast.now_playing",
                             "",
                             "Banner",
                             "Live TV now playing banner with PVR indicator",
                             {24, 96, 976, 170},
                             {24, 96, 976, 170},
                             true,
                             true,
                             cur ? cur->name : "None",
                             "banner",
                             pvr.recording ? "recording" : "live",
                             ""});
    ViewRegistry().Register({"broadcast.epg.grid",
                             "",
                             "Grid",
                             "Channels, EPG, Favorites, Reservations & Deleted",
                             {24, 280, 976, 400},
                             {24, 280, 976, 400},
                             false,
                             true,
                             active_tab_,
                             "grid",
                             std::to_string(model_->ListChannels().size()),
                             ""});
  }

  std::unique_ptr<broadcast_domain::BroadcastModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_bar_;
  StackLayout banner_container_;
  StackLayout body_container_;
  std::string active_tab_ = "epg";
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  BroadcastUiApp app(argc, argv);
  return app.Run();
}
