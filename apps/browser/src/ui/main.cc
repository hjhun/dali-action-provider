#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/layout-types.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/types/ui-color.h>
#include <dali-ui-foundation/public-api/views/text-controls/input-field.h>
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
#include "model/browser_model.h"
#include "oneui_dali/components.h"
#include "provider/browser_fg_provider.h"
#include "provider/browser_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.browser";
constexpr const char* kLogTag = "DALI_BROWSER_UI";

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

class BrowserUiApp final : public action_common::OneUiAppBase,
                           public Dali::ConnectionTracker {
 public:
  BrowserUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~BrowserUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<browser_domain::BrowserModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed BrowserModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Samsung Internet", "One UI Browser & Media Player");

    tab_strip_ = StackLayout::New();
    tab_strip_.SetOrientation(StackOrientation::HORIZONTAL);
    tab_strip_.SetSpacing(8.0f);
    tab_strip_.SetRequestedWidth(MATCH_PARENT);
    tab_strip_.SetRequestedHeight(WRAP_CONTENT);
    scaffold_->Content().Add(tab_strip_);

    addr_bar_ = StackLayout::New();
    addr_bar_.SetOrientation(StackOrientation::HORIZONTAL);
    addr_bar_.SetSpacing(8.0f);
    addr_bar_.SetPadding(12.0f);
    addr_bar_.SetRequestedWidth(MATCH_PARENT);
    addr_bar_.SetRequestedHeight(WRAP_CONTENT);
    addr_bar_.SetCornerRadius(22.0f);
    addr_bar_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    addr_bar_.SetBackgroundColor(Hex(0xFFFFFF));
    addr_bar_.SetProperty(Dali::Actor::Property::NAME, "browser.addressbar");
    scaffold_->Content().Add(addr_bar_);
    BuildOmnibox();

    split_row_ = StackLayout::New();
    split_row_.SetOrientation(StackOrientation::HORIZONTAL);
    split_row_.SetSpacing(14.0f);
    split_row_.SetRequestedWidth(MATCH_PARENT);
    split_row_.SetRequestedHeight(WRAP_CONTENT);

    page_col_ = StackLayout::New();
    page_col_.SetOrientation(StackOrientation::VERTICAL);
    page_col_.SetSpacing(12.0f);
    page_col_.SetRequestedWidth(MATCH_PARENT);
    page_col_.SetRequestedHeight(WRAP_CONTENT);
    page_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.55f));

    side_col_ = StackLayout::New();
    side_col_.SetOrientation(StackOrientation::VERTICAL);
    side_col_.SetSpacing(12.0f);
    side_col_.SetRequestedWidth(MATCH_PARENT);
    side_col_.SetRequestedHeight(WRAP_CONTENT);
    side_col_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    split_row_.Add(page_col_);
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
              std::make_unique<browser_domain::BrowserModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<browser_domain::BrowserViewFactory>(
                  ViewRegistry()));
          set->Keep(std::make_unique<
                        rpc_port::implbrowser::stub::TizenActionBrowser>())
              .Listen(std::make_shared<browser_domain::BrowserFgFactory>(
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
    BrowserUiApp* self;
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

  // Persistent search/URL field: built once so RefreshContent() never drops
  // in-progress typing.
  void BuildOmnibox() {
    auto row = StackLayout::New();
    row.SetOrientation(StackOrientation::HORIZONTAL);
    row.SetSpacing(8.0f);
    row.SetRequestedWidth(MATCH_PARENT);
    row.SetRequestedHeight(WRAP_CONTENT);
    row.SetProperty(Dali::Actor::Property::NAME, "browser.omnibox");

    omni_input_ = Dali::Ui::InputField::New();
    omni_input_.SetPlaceholder("Search or type a URL");
    omni_input_.SetTextColor(Hex(0x0F172A));
    omni_input_.SetRequestedWidth(MATCH_PARENT);
    omni_input_.SetRequestedHeight(WRAP_CONTENT);
    omni_input_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    omni_input_.SetProperty(Dali::Actor::Property::NAME,
                            "browser.omnibox.input");
    row.Add(omni_input_);
    row.Add(MakePill("Go", true, Hex(0x0381FE), Hex(0xFFFFFF),
                     [this]() { SubmitOmnibox(); }));
    scaffold_->Content().Add(row);
  }

  void SubmitOmnibox() {
    if (!omni_input_ || !model_) return;
    const std::string text(omni_input_.GetText().CStr());
    if (text.empty()) {
      scaffold_->SetStatusText("Type a keyword or URL first");
      return;
    }
    std::string url_reason;
    const bool is_url =
        text.find(' ') == std::string::npos &&
        browser_domain::BrowserModel::NormalizeAndValidateUrl(text, url_reason)
            .has_value();
    const auto r = is_url ? model_->OpenPage(text) : model_->SearchWeb(text);
    action_common::TraceOk("ui_omnibox_submit", "browser.omnibox",
                           std::string("kind=") + (is_url ? "url" : "search") +
                               ",ok=" + (r.success ? "1" : "0"));
    if (r.success) {
      omni_input_.SetText("");
      scaffold_->SetStatusText(is_url ? "Opened " + text
                                      : "Searched \"" + text + "\"");
    } else {
      scaffold_->SetStatusText(r.reason);
    }
    ScheduleRefresh();
  }

  void ClearChildren(StackLayout layout) {
    while (layout.GetChildCount() > 0) layout.Remove(layout.GetChildAt(0));
  }

  Dali::Ui::TextButton MakePill(const std::string& label, bool active,
                                UiColor active_bg, UiColor active_fg,
                                std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(11.0f, 11.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(16.0f);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(active ? active_bg : Hex(0xE8EEF5));
    btn.SetTextColor(active ? active_fg : Hex(0x1E293B));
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

  void RefreshContent() {
    if (!model_ || !tab_strip_ || !addr_bar_ || !page_col_ || !side_col_)
      return;
    const auto tabs = model_->GetTabs();
    const auto cur_tab = model_->GetCurrentTab();
    const auto media = model_->GetMedia();
    const std::string screen = model_->CurrentScreen();
    const int zoom = model_->ZoomPercent();
    const bool secret = model_->IsSecretMode();

    ClearChildren(tab_strip_);
    ClearChildren(addr_bar_);
    ClearChildren(page_col_);
    ClearChildren(side_col_);

    // 1. Tab Strip
    for (const auto& t : tabs) {
      std::string lbl = (t.secret ? "[S] " : "") + t.page.title;
      if (lbl.size() > 22) lbl = lbl.substr(0, 20) + "..";
      const std::string tid = t.id;
      tab_strip_.Add(
          MakePill(lbl, t.focused, t.secret ? Hex(0x4C1D95) : Hex(0x0381FE),
                   Hex(0xFFFFFF), [this, tid]() {
                     model_->ControlTab("switch", std::nullopt, tid,
                                        std::nullopt, false, nullptr);
                     ScheduleRefresh();
                   }));
    }
    tab_strip_.Add(
        MakePill("+ Tab", false, Hex(0x0381FE), Hex(0xFFFFFF), [this]() {
          model_->ControlTab("create", std::nullopt, std::nullopt, std::nullopt,
                             false, nullptr);
          ScheduleRefresh();
        }));

    // 2. Address / URL Bar
    addr_bar_.Add(MakePill("<", false, Hex(0x0381FE), Hex(0xFFFFFF), [this]() {
      model_->Navigate("back", std::nullopt, std::nullopt);
      ScheduleRefresh();
    }));
    addr_bar_.Add(MakePill(">", false, Hex(0x0381FE), Hex(0xFFFFFF), [this]() {
      model_->Navigate("forward", std::nullopt, std::nullopt);
      ScheduleRefresh();
    }));
    addr_bar_.Add(MakePill("R", false, Hex(0x0381FE), Hex(0xFFFFFF), [this]() {
      model_->Navigate("refresh", std::nullopt, std::nullopt);
      ScheduleRefresh();
    }));
    auto url_pill = StackLayout::New();
    url_pill.SetOrientation(StackOrientation::HORIZONTAL);
    url_pill.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
    url_pill.SetCornerRadius(16.0f);
    url_pill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    url_pill.SetBackgroundColor(secret ? Hex(0x312E81) : Hex(0xF1F5F9));
    url_pill.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    auto url_lbl = Dali::Ui::Label::New(
        (cur_tab ? cur_tab->page.url : std::string("about:blank")).c_str());
    url_lbl.SetFontSize(Tokens().typography.body_sp - 1.0f);
    url_lbl.SetTextColor(secret ? Hex(0xE0E7FF) : Hex(0x0F172A));
    url_pill.Add(url_lbl);
    addr_bar_.Add(url_pill);
    addr_bar_.Add(
        MakeBadge(std::to_string(zoom) + "%", Hex(0xE2E8F0), Hex(0x1E293B)));
    addr_bar_.Add(MakeBadge(model_->IsFullscreen() ? "FULL" : screen,
                            Hex(0xDBEAFE), Hex(0x1D4ED8)));

    // 3. Rendered Page Preview Surface
    auto page_card = StackLayout::New();
    page_card.SetOrientation(StackOrientation::VERTICAL);
    page_card.SetSpacing(12.0f);
    page_card.SetPadding(20.0f);
    page_card.SetRequestedWidth(MATCH_PARENT);
    page_card.SetRequestedHeight(WRAP_CONTENT);
    page_card.SetCornerRadius(24.0f);
    page_card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    page_card.SetBackgroundColor(secret ? Hex(0x1E1B4B) : Hex(0xFFFFFF));
    page_card.SetProperty(Dali::Actor::Property::NAME, "browser.page.surface");

    auto p_badges = StackLayout::New();
    p_badges.SetOrientation(StackOrientation::HORIZONTAL);
    p_badges.SetSpacing(8.0f);
    p_badges.Add(MakeBadge(secret ? "SECRET MODE" : "HTTPS VERIFIED",
                           secret ? Hex(0x7C3AED) : Hex(0xDCFCE7),
                           secret ? Hex(0xFFFFFF) : Hex(0x166534)));
    p_badges.Add(
        MakeBadge("Scroll Y: " + std::to_string(model_->ScrollY()) + "px",
                  Hex(0xF1F5F9), Hex(0x334155)));
    page_card.Add(p_badges);

    auto p_title = Dali::Ui::Label::New(
        (cur_tab ? cur_tab->page.title : std::string("No open tabs")).c_str());
    p_title.SetFontSize(Tokens().typography.title_sp);
    p_title.SetTextColor(secret ? Hex(0xFFFFFF) : Hex(0x0F172A));
    page_card.Add(p_title);

    auto p_details = Dali::Ui::Label::New(
        (cur_tab ? cur_tab->page.details
                 : std::string("Open a URL or create a tab to begin browsing."))
            .c_str());
    p_details.SetMultiLine(true);
    p_details.SetFontSize(Tokens().typography.body_sp);
    p_details.SetTextColor(secret ? Hex(0xC7D2FE) : Hex(0x475569));
    page_card.Add(p_details);

    // Embedded Media Control Bar
    if (media.has_value()) {
      auto mbox = StackLayout::New();
      mbox.SetOrientation(StackOrientation::VERTICAL);
      mbox.SetSpacing(8.0f);
      mbox.SetPadding(14.0f);
      mbox.SetRequestedWidth(MATCH_PARENT);
      mbox.SetCornerRadius(16.0f);
      mbox.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      mbox.SetBackgroundColor(Hex(0x0F172A));

      auto m_head = StackLayout::New();
      m_head.SetOrientation(StackOrientation::HORIZONTAL);
      m_head.SetRequestedWidth(MATCH_PARENT);
      auto m_title = Dali::Ui::Label::New(
          (std::string(media->playing ? "PLAYING · " : "PAUSED · ") +
           media->title)
              .c_str());
      m_title.SetFontSize(Tokens().typography.body_sp - 1.0f);
      m_title.SetTextColor(Hex(0xFFFFFF));
      m_title.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
      auto m_time =
          Dali::Ui::Label::New((FormatSec(media->position_sec) + " / " +
                                FormatSec(media->duration_sec))
                                   .c_str());
      m_time.SetFontSize(Tokens().typography.caption_sp + 1.0f);
      m_time.SetTextColor(Hex(0x7CC4FA));
      m_head.Add(m_title);
      m_head.Add(m_time);
      mbox.Add(m_head);

      const float ratio =
          media->duration_sec > 0
              ? std::max(
                    0.02f,
                    std::min(1.0f, static_cast<float>(media->position_sec) /
                                       static_cast<float>(media->duration_sec)))
              : 0.02f;
      auto track = StackLayout::New();
      track.SetOrientation(StackOrientation::HORIZONTAL);
      track.SetRequestedWidth(MATCH_PARENT);
      track.SetRequestedHeight(6.0f);
      track.SetCornerRadius(3.0f);
      track.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      track.SetBackgroundColor(Hex(0x334155));
      auto fill = StackLayout::New();
      fill.SetRequestedWidth(0.0f);
      fill.SetRequestedHeight(6.0f);
      fill.SetCornerRadius(3.0f);
      fill.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      fill.SetBackgroundColor(Hex(0x38BDF8));
      fill.SetLayoutParams(StackLayoutParams::New().SetWeight(ratio));
      auto rem = StackLayout::New();
      rem.SetRequestedWidth(0.0f);
      rem.SetRequestedHeight(6.0f);
      rem.SetLayoutParams(
          StackLayoutParams::New().SetWeight(std::max(0.001f, 1.0f - ratio)));
      track.Add(fill);
      track.Add(rem);
      mbox.Add(track);

      auto m_btns = StackLayout::New();
      m_btns.SetOrientation(StackOrientation::HORIZONTAL);
      m_btns.SetSpacing(6.0f);
      m_btns.Add(MakePill(media->playing ? "Pause" : "Play", true,
                          Hex(0x38BDF8), Hex(0x0F172A), [this, media]() {
                            model_->ControlMedia(media->playing ? "pause"
                                                                : "play");
                            ScheduleRefresh();
                          }));
      m_btns.Add(
          MakePill("-10s", false, Hex(0x38BDF8), Hex(0x0F172A), [this]() {
            model_->ControlMedia("skipbackward", std::nullopt, 10);
            ScheduleRefresh();
          }));
      m_btns.Add(
          MakePill("+10s", false, Hex(0x38BDF8), Hex(0x0F172A), [this]() {
            model_->ControlMedia("skipforward", std::nullopt, 10);
            ScheduleRefresh();
          }));
      m_btns.Add(
          MakePill("Next Track", false, Hex(0x38BDF8), Hex(0x0F172A), [this]() {
            model_->ControlMedia("nexttrack");
            ScheduleRefresh();
          }));
      mbox.Add(m_btns);
      page_card.Add(mbox);
    }
    page_col_.Add(page_card);

    // 4. Side Column: Bookmarks & History Cards
    oneui_dali::OneUiCard bm_card(Tokens(), "Bookmarks");
    for (const auto& entry : model_->SearchPageList("bookmark", "", 5)) {
      oneui_dali::OneUiListItem row(
          Tokens(), {entry.page.title, entry.page.url, entry.id, false, false,
                     true, "browser.bookmark." + entry.id});
      bm_card.AddChild(row.Root());
    }
    side_col_.Add(bm_card.Root());

    oneui_dali::OneUiCard hist_card(Tokens(), "Recent History");
    for (const auto& entry : model_->SearchPageList("history", "", 3)) {
      oneui_dali::OneUiListItem row(
          Tokens(), {entry.page.title, entry.page.url,
                     std::to_string(entry.visit_count) + "x", false, false,
                     false, "browser.history." + entry.id});
      hist_card.AddChild(row.Root());
    }
    side_col_.Add(hist_card.Root());

    scaffold_->SetSubtitle("Tabs: " + std::to_string(tabs.size()) +
                           "  |  Screen: " + screen +
                           "  |  Zoom: " + std::to_string(zoom) +
                           "%  |  Last: " + model_->LastAction());
    (void)Col;

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"browser.addressbar",
                             "",
                             "AddressBar",
                             "Browser URL bar with back/forward/refresh",
                             {24, 140, 976, 56},
                             {24, 140, 976, 56},
                             true,
                             true,
                             cur_tab ? cur_tab->page.url : "about:blank",
                             "textbox",
                             std::to_string(zoom) + "%",
                             ""});
    ViewRegistry().Register(
        {"browser.omnibox.input",
         "",
         "SearchBar",
         "Type a keyword to search or a URL to open, then Go",
         {24, 200, 976, 48},
         {24, 200, 976, 48},
         false,
         true,
         "Search or type a URL",
         "searchbox",
         omni_input_ ? omni_input_.GetText().CStr() : "",
         ""});
    ViewRegistry().Register({"browser.page.surface",
                             "",
                             "WebPage",
                             "Rendered page preview and embedded media player",
                             {24, 210, 580, 360},
                             {24, 210, 580, 360},
                             false,
                             true,
                             cur_tab ? cur_tab->page.title : "Empty",
                             "region",
                             screen,
                             ""});
    ViewRegistry().Register(
        {"browser.bookmarks.list",
         "",
         "List",
         "Saved browser bookmarks",
         {620, 210, 380, 200},
         {620, 210, 380, 200},
         false,
         true,
         "Bookmarks",
         "list",
         std::to_string(model_->SearchPageList("bookmark").size()),
         ""});
  }

  std::unique_ptr<browser_domain::BrowserModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  StackLayout tab_strip_;
  StackLayout addr_bar_;
  Dali::Ui::InputField omni_input_;
  StackLayout split_row_;
  StackLayout page_col_;
  StackLayout side_col_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  BrowserUiApp app(argc, argv);
  return app.Run();
}
