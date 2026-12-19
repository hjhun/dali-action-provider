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
#include "model/presentation_model.h"
#include "oneui_dali/components.h"
#include "provider/presentation_fg_provider.h"
#include "provider/presentation_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.presentation";
constexpr const char* kLogTag = "DALI_PRESENTATION_UI";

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

class PresentationUiApp final : public action_common::OneUiAppBase,
                                public Dali::ConnectionTracker {
 public:
  PresentationUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kDark),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~PresentationUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<presentation_domain::PresentationModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed PresentationModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Presentation Overlay", "Active Assistant Nudge & Chips");

    overlay_slot_ = StackLayout::New();
    overlay_slot_.SetOrientation(StackOrientation::VERTICAL);
    overlay_slot_.SetRequestedWidth(MATCH_PARENT);
    overlay_slot_.SetRequestedHeight(WRAP_CONTENT);

    history_slot_ = StackLayout::New();
    history_slot_.SetOrientation(StackOrientation::VERTICAL);
    history_slot_.SetSpacing(10.0f);
    history_slot_.SetRequestedWidth(MATCH_PARENT);
    history_slot_.SetRequestedHeight(WRAP_CONTENT);

    scaffold_->Content().Add(overlay_slot_);
    scaffold_->Content().Add(history_slot_);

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
          set->Keep(std::make_unique<presentation_domain::PresentationModel>(
              worker_store));
      set->Keep(std::make_unique<rpc_port::implview::stub::TizenActionView>())
          .Listen(
              std::make_shared<presentation_domain::PresentationViewFactory>(
                  ViewRegistry()));
      set
          ->Keep(std::make_unique<
                 rpc_port::implpresentation::stub::TizenActionPresentation>())
          .Listen(std::make_shared<presentation_domain::PresentationFgFactory>(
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
    PresentationUiApp* self;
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
    if (!model_ || !overlay_slot_ || !history_slot_) return;
    const auto active = model_->ActiveNudge();
    const auto history = model_->History(5);

    ClearChildren(overlay_slot_);
    auto card = StackLayout::New();
    card.SetOrientation(StackOrientation::VERTICAL);
    card.SetSpacing(14.0f);
    card.SetPadding(26.0f);
    card.SetRequestedWidth(MATCH_PARENT);
    card.SetRequestedHeight(WRAP_CONTENT);
    card.SetCornerRadius(28.0f);
    card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    card.SetBackgroundColor(Hex(0x1E293B));

    auto badge =
        Dali::Ui::Label::New(("ACTIVE NUDGE  ·  #" + std::to_string(active.id) +
                              "  ·  " + active.created_at)
                                 .c_str());
    badge.SetFontSize(11.0f);
    badge.SetTextColor(Hex(0x60A5FA));
    card.Add(badge);

    auto title = Dali::Ui::Label::New(active.title.c_str());
    title.SetFontSize(Tokens().typography.display_sp);
    title.SetTextColor(Hex(0xFFFFFF));
    card.Add(title);

    auto chips = StackLayout::New();
    chips.SetOrientation(StackOrientation::HORIZONTAL);
    chips.SetSpacing(10.0f);
    bool has_chips = false;

    for (const auto& item : active.contents) {
      if (item.type == "action") {
        has_chips = true;
        auto chip = Dali::Ui::TextButton::New(item.value.c_str());
        chip.SetFontSize(Tokens().typography.body_sp);
        chip.SetPadding(16.0f, 16.0f, 8.0f, 8.0f);
        chip.SetCornerRadius(20.0f);
        chip.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
        chip.SetBackgroundColor(Hex(0x2563EB));
        chip.SetTextColor(Hex(0xFFFFFF));
        chip.ClickedSignal().Connect(
            this,
            [this, val = item.value](Dali::Ui::View, Dali::Ui::InputEvent) {
              action_common::TraceUiClick("presentation.chip." + val);
              model_->RecordAction("Chip", val);
              ScheduleRefresh();
            });
        chips.Add(chip);
      } else {
        auto line = StackLayout::New();
        line.SetOrientation(StackOrientation::HORIZONTAL);
        line.SetSpacing(10.0f);
        line.SetPadding(12.0f);
        line.SetRequestedWidth(MATCH_PARENT);
        line.SetCornerRadius(14.0f);
        line.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
        line.SetBackgroundColor(Hex(0x0F172A));

        auto tag = Dali::Ui::Label::New(item.type.c_str());
        tag.SetFontSize(11.0f);
        tag.SetTextColor(Hex(item.type == "tip" ? 0x34D399 : 0x93C5FD));
        line.Add(tag);

        auto val = Dali::Ui::Label::New(item.value.c_str());
        val.SetFontSize(Tokens().typography.body_sp + 1.0f);
        val.SetTextColor(Hex(0xF8FAFC));
        val.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
        line.Add(val);
        card.Add(line);
      }
    }
    if (has_chips) card.Add(chips);
    overlay_slot_.Add(card);

    ClearChildren(history_slot_);
    auto hdr = Dali::Ui::Label::New(
        ("Recent Nudges (" + std::to_string(history.size()) + ")").c_str());
    hdr.SetFontSize(Tokens().typography.headline_sp);
    hdr.SetTextColor(Col(Tokens().colors.on_surface));
    history_slot_.Add(hdr);

    for (const auto& h : history) {
      auto row = StackLayout::New();
      row.SetOrientation(StackOrientation::HORIZONTAL);
      row.SetSpacing(10.0f);
      row.SetPadding(14.0f);
      row.SetRequestedWidth(MATCH_PARENT);
      row.SetCornerRadius(16.0f);
      row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      row.SetBackgroundColor(Hex(0x111827));

      auto ht = Dali::Ui::Label::New(h.title.c_str());
      ht.SetFontSize(Tokens().typography.body_sp);
      ht.SetTextColor(Hex(0xFFFFFF));
      ht.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      row.Add(ht);

      auto hm = Dali::Ui::Label::New(
          (std::to_string(h.contents.size()) + " items  ·  " + h.created_at)
              .c_str());
      hm.SetFontSize(11.0f);
      hm.SetTextColor(Hex(0x94A3B8));
      row.Add(hm);

      // The history list advertises hint=select_item; a tap re-presents
      // that nudge so touch users and agents share one replay path.
      if (h.id != active.id) {
        auto replay = Dali::Ui::TextButton::New("Show again");
        replay.SetFontSize(Tokens().typography.caption_sp);
        replay.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
        replay.SetCornerRadius(16.0f);
        replay.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
        replay.SetBackgroundColor(Hex(0x334155));
        replay.SetTextColor(Hex(0xFFFFFF));
        replay.ClickedSignal().Connect(
            this, [this, card = h](Dali::Ui::View, Dali::Ui::InputEvent) {
              action_common::TraceUiClick("presentation.history.replay");
              const auto res = model_->ShowNudge(card.title, card.contents);
              if (!res.success) {
                action_common::TraceWarnErr("action_err", "presentation.replay",
                                            res.reason);
                return;
              }
              model_->RecordAction("Replay", card.title);
              ScheduleRefresh();
            });
        row.Add(replay);
      }
      history_slot_.Add(row);
    }

    scaffold_->SetSubtitle("Active: " + active.title + "  |  Items: " +
                           std::to_string(active.contents.size()) +
                           "  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"presentation.nudge.card",
                             "",
                             "Card",
                             "Active nudge presentation overlay card",
                             {24, 96, 976, 260},
                             {24, 96, 976, 260},
                             true,
                             true,
                             active.title,
                             "dialog",
                             std::to_string(active.contents.size()) + " items",
                             ""});
    ViewRegistry().Register({"presentation.history.list",
                             "",
                             "List",
                             "Recent displayed nudge history",
                             {24, 380, 976, 220},
                             {24, 380, 976, 220},
                             false,
                             true,
                             "History",
                             "list",
                             std::to_string(history.size()),
                             ""});
  }

  std::unique_ptr<presentation_domain::PresentationModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout overlay_slot_;
  StackLayout history_slot_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  PresentationUiApp app(argc, argv);
  return app.Run();
}
