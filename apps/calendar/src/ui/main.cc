#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/grid-layout-params.h>
#include <dali-ui-foundation/public-api/layouts/grid-layout.h>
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
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/calendar_model.h"
#include "oneui_dali/components.h"
#include "provider/calendar_fg_provider.h"
#include "provider/calendar_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.calendar";
constexpr const char* kLogTag = "DALI_CALENDAR_UI";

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

UiColor AccentForColorId(const std::string& color_id) {
  if (color_id == "green") return Hex(0x1D9A55);
  if (color_id == "orange") return Hex(0xF59E0B);
  if (color_id == "red") return Hex(0xDB332A);
  if (color_id == "purple") return Hex(0x7C3AED);
  return Hex(0x0381FE);
}

std::string MonthName(int month) {
  static constexpr const char* kNames[] = {
      "January", "February", "March",     "April",   "May",      "June",
      "July",    "August",   "September", "October", "November", "December"};
  if (month < 1 || month > 12) return "Unknown";
  return kNames[month - 1];
}

std::string FormatYmd(int y, int m, int d) {
  char buf[16];
  std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d", y, m, d);
  return std::string(buf);
}

std::string FormatTimeRange(const calendar_domain::CalendarEvent& ev) {
  if (ev.is_all_day || ev.start_date.size() < 16) {
    return "All day";
  }
  const std::string st = ev.start_date.substr(11, 5);
  if (ev.end_date.size() >= 16) {
    return st + " - " + ev.end_date.substr(11, 5);
  }
  return st;
}

std::string ToLower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

class CalendarUiApp final : public action_common::OneUiAppBase,
                            public Dali::ConnectionTracker {
 public:
  CalendarUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~CalendarUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<calendar_domain::CalendarModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed CalendarModel");
      return false;
    }

    today_ymd_ = calendar_domain::CalendarModel::TodayDateString();
    selected_ymd_ = today_ymd_;
    view_year_ = std::atoi(today_ymd_.substr(0, 4).c_str());
    view_month_ = std::atoi(today_ymd_.substr(5, 2).c_str());

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Calendar", "One UI Month & Agenda");

    // Top action controls: Today + Show All toggle.
    auto today_btn = MakePillButton("Today", false, [this]() {
      today_ymd_ = calendar_domain::CalendarModel::TodayDateString();
      selected_ymd_ = today_ymd_;
      view_year_ = std::atoi(today_ymd_.substr(0, 4).c_str());
      view_month_ = std::atoi(today_ymd_.substr(5, 2).c_str());
      show_all_month_ = false;
      ScheduleRefresh();
    });
    auto month_toggle = MakePillButton("Full Month Agenda", false, [this]() {
      show_all_month_ = !show_all_month_;
      ScheduleRefresh();
    });
    month_toggle_btn_ = month_toggle;
    scaffold_->AddActionControl(today_btn);
    scaffold_->AddActionControl(month_toggle);

    // Search bar.
    search_bar_ =
        std::make_unique<oneui_dali::OneUiSearchBar>(Tokens(), "Search events");
    search_bar_->Field().TextChangedSignal().Connect(
        this, [this](Dali::Ui::View) {
          if (search_bar_) {
            search_query_ = search_bar_->Text();
            ScheduleRefresh();
          }
        });
    scaffold_->Content().Add(search_bar_->Root());

    // Responsive split container (Month grid | Agenda panel).
    split_container_ = StackLayout::New();
    split_container_.SetOrientation(StackOrientation::HORIZONTAL);
    split_container_.SetSpacing(Tokens().spacing.md_dp);
    split_container_.SetRequestedWidth(MATCH_PARENT);
    split_container_.SetRequestedHeight(WRAP_CONTENT);

    month_pane_ = StackLayout::New();
    month_pane_.SetOrientation(StackOrientation::VERTICAL);
    month_pane_.SetSpacing(Tokens().spacing.sm_dp);
    month_pane_.SetBackgroundColor(Col(Tokens().colors.surface));
    month_pane_.SetCornerRadius(Tokens().radii.card_dp);
    month_pane_.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    month_pane_.SetPadding(Tokens().spacing.md_dp);
    month_pane_.SetRequestedWidth(MATCH_PARENT);
    month_pane_.SetRequestedHeight(WRAP_CONTENT);
    month_pane_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.05f));

    agenda_pane_ = StackLayout::New();
    agenda_pane_.SetOrientation(StackOrientation::VERTICAL);
    agenda_pane_.SetSpacing(Tokens().spacing.sm_dp);
    agenda_pane_.SetRequestedWidth(MATCH_PARENT);
    agenda_pane_.SetRequestedHeight(WRAP_CONTENT);
    agenda_pane_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    // Month header row inside month_pane_.
    auto month_hdr = StackLayout::New();
    month_hdr.SetOrientation(StackOrientation::HORIZONTAL);
    month_hdr.SetSpacing(8.0f);
    month_hdr.SetRequestedWidth(MATCH_PARENT);
    month_hdr.SetRequestedHeight(WRAP_CONTENT);

    month_hdr.Add(MakePillButton("<", false, [this]() {
      if (--view_month_ < 1) {
        view_month_ = 12;
        --view_year_;
      }
      ScheduleRefresh();
    }));

    month_title_label_ = Dali::Ui::Label::New("");
    month_title_label_.SetFontSize(Tokens().typography.headline_sp);
    month_title_label_.SetTextColor(Col(Tokens().colors.on_surface));
    month_title_label_.SetHorizontalTextAlignment(
        Dali::Ui::Text::Alignment::CENTER);
    month_title_label_.SetLayoutParams(
        StackLayoutParams::New().SetWeight(1.0f));
    month_hdr.Add(month_title_label_);

    month_hdr.Add(MakePillButton(">", false, [this]() {
      if (++view_month_ > 12) {
        view_month_ = 1;
        ++view_year_;
      }
      ScheduleRefresh();
    }));
    month_pane_.Add(month_hdr);

    // 7-column GridLayout for calendar month.
    month_grid_ = GridLayout::New();
    month_grid_.SetRequestedWidth(MATCH_PARENT);
    month_grid_.SetRequestedHeight(WRAP_CONTENT);
    month_grid_.SetColumnSpacing(4.0f);
    month_grid_.SetRowSpacing(6.0f);
    for (int c = 0; c < 7; ++c) {
      month_grid_.AddColumnDefinition(GridLength::Star(1.0f));
    }
    month_grid_.AddRowDefinition(GridLength::Absolute(26.0f));
    for (int r = 0; r < 6; ++r) {
      month_grid_.AddRowDefinition(GridLength::Absolute(56.0f));
    }
    month_pane_.Add(month_grid_);

    // Quick-Add card inside agenda_pane_.
    auto add_card = StackLayout::New();
    add_card.SetOrientation(StackOrientation::HORIZONTAL);
    add_card.SetSpacing(8.0f);
    add_card.SetBackgroundColor(Col(Tokens().colors.surface));
    add_card.SetCornerRadius(Tokens().radii.card_dp);
    add_card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    add_card.SetPadding(12.0f, 12.0f, 8.0f, 8.0f);
    add_card.SetRequestedWidth(MATCH_PARENT);
    add_card.SetRequestedHeight(52.0f);

    add_input_ = Dali::Ui::InputField::New();
    add_input_.SetPlaceholder("New event title...");
    add_input_.SetTextColor(Col(Tokens().colors.on_surface));
    add_input_.SetRequestedWidth(MATCH_PARENT);
    add_input_.SetRequestedHeight(WRAP_CONTENT);
    add_input_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    add_card.Add(add_input_);

    add_card.Add(MakePillButton("+ Add", true, [this]() {
      if (!add_input_) {
        return;
      }
      const std::string title(add_input_.GetText().CStr());
      if (title.empty()) {
        scaffold_->SetStatusText("Enter a title before adding");
        return;
      }
      calendar_domain::CalendarEvent ev;
      ev.title = title;
      ev.start_date = selected_ymd_ + "T15:00:00Z";
      ev.end_date = selected_ymd_ + "T16:00:00Z";
      ev.color_id = "blue";
      calendar_domain::CalendarEvent created;
      const auto r = model_->AddEvent(ev, created);
      if (r.success) {
        add_input_.SetText("");
        scaffold_->SetStatusText("Added: " + created.title);
      } else {
        scaffold_->SetStatusText(r.reason);
      }
      ScheduleRefresh();
    }));
    agenda_pane_.Add(add_card);

    agenda_card_ = std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Agenda");
    agenda_pane_.Add(agenda_card_->Root());

    split_container_.Add(month_pane_);
    split_container_.Add(agenda_pane_);
    scaffold_->Content().Add(split_container_);

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(window,
                                [this](const oneui_dali::ResponsiveMetrics& m) {
                                  ApplySplitOrientation(m);
                                });

    RefreshContent();

    // TIDL stubs run on the tizen-core worker with a worker-owned StateStore;
    // UI effects are marshaled back with PostToUi().
    const bool stubs_ok =
        InstallTidlBindings([this](action_common::StateStore& worker_store) {
          auto set = std::make_shared<action_common::TidlBindingSet>();
          auto& model = set->Keep(
              std::make_unique<calendar_domain::CalendarModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<calendar_domain::CalendarViewFactory>(
                  ViewRegistry()));
          set->Keep(std::make_unique<
                        rpc_port::implcalendar::stub::TizenActionCalendar>())
              .Listen(std::make_shared<calendar_domain::CalendarFgFactory>(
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
               "External StateStore update detected; refreshing Calendar UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    CalendarUiApp* self;
  };

  void ScheduleRefresh() {
    if (refresh_pending_.exchange(true)) {
      return;
    }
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

  void ApplySplitOrientation(const oneui_dali::ResponsiveMetrics& m) {
    if (!split_container_) {
      return;
    }
    const bool compact = (m.breakpoint == oneui_dali::Breakpoint::kCompact);
    split_container_.SetOrientation(compact ? StackOrientation::VERTICAL
                                            : StackOrientation::HORIZONTAL);
  }

  Dali::Ui::TextButton MakePillButton(const std::string& label, bool active,
                                      std::function<void()> on_click) {
    auto btn = Dali::Ui::TextButton::New(label.c_str());
    btn.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    btn.SetPadding(12.0f, 12.0f, 6.0f, 6.0f);
    btn.SetCornerRadius(Tokens().radii.button_dp);
    btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    btn.SetBackgroundColor(Col(active ? Tokens().colors.primary
                                      : Tokens().colors.surface_variant));
    btn.SetTextColor(
        Col(active ? Tokens().colors.on_primary : Tokens().colors.on_surface));
    btn.SetProperty(Dali::Actor::Property::NAME, label.c_str());
    btn.ClickedSignal().Connect(
        this, [on_click, label](Dali::Ui::View, Dali::Ui::InputEvent) {
          action_common::TraceUiClick(label);
          if (on_click) {
            on_click();
          }
        });
    return btn;
  }

  void RebuildMonthGrid(
      const std::unordered_map<std::string, std::vector<std::string>>&
          dots_by_day) {
    while (month_grid_.GetChildCount() > 0) {
      month_grid_.Remove(month_grid_.GetChildAt(0));
    }
    month_title_label_.SetText(
        (MonthName(view_month_) + " " + std::to_string(view_year_)).c_str());

    static constexpr const char* kWeekdays[] = {"Sun", "Mon", "Tue", "Wed",
                                                "Thu", "Fri", "Sat"};
    for (int c = 0; c < 7; ++c) {
      auto wd = Dali::Ui::Label::New(kWeekdays[c]);
      wd.SetFontSize(Tokens().typography.caption_sp);
      wd.SetTextColor(
          c == 0 ? Hex(0xDB332A)
                 : (c == 6 ? Hex(0x0381FE)
                           : Col(Tokens().colors.on_surface_secondary)));
      wd.SetHorizontalTextAlignment(Dali::Ui::Text::Alignment::CENTER);
      wd.SetLayoutParams(GridLayoutParams::New()
                             .SetRow(0)
                             .SetColumn(c)
                             .SetHorizontalAlignment(LayoutAlignment::CENTER)
                             .SetVerticalAlignment(LayoutAlignment::CENTER));
      month_grid_.Add(wd);
    }

    const int first_dow =
        calendar_domain::CalendarModel::DayOfWeek(view_year_, view_month_, 1);
    const int days =
        calendar_domain::CalendarModel::DaysInMonth(view_year_, view_month_);

    for (int d = 1; d <= days; ++d) {
      const int idx = first_dow + (d - 1);
      const int row = 1 + (idx / 7);
      const int col = idx % 7;
      const std::string ymd = FormatYmd(view_year_, view_month_, d);
      const bool is_selected = (ymd == selected_ymd_);
      const bool is_today = (ymd == today_ymd_);

      auto cell = StackLayout::New();
      cell.SetOrientation(StackOrientation::VERTICAL);
      cell.SetSpacing(3.0f);
      cell.SetPadding(2.0f, 2.0f, 6.0f, 4.0f);
      cell.SetCornerRadius(14.0f);
      cell.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      cell.SetBackgroundColor(
          is_selected ? Col(Tokens().colors.primary)
                      : (is_today ? Col(Tokens().colors.primary_container)
                                  : Col(Tokens().colors.surface)));
      cell.SetLayoutParams(GridLayoutParams::New().SetRow(row).SetColumn(col));

      auto btn = Dali::Ui::TextButton::New(std::to_string(d).c_str());
      btn.SetFontSize(Tokens().typography.body_sp);
      btn.SetRequestedWidth(MATCH_PARENT);
      btn.SetRequestedHeight(30.0f);
      btn.SetPadding(0.0f);
      btn.SetHorizontalAlignment(LayoutAlignment::CENTER);
      btn.SetVerticalAlignment(LayoutAlignment::CENTER);
      btn.SetBackgroundColor(UiColor(0.0f, 0.0f, 0.0f, 0.0f));
      btn.SetTextColor(
          is_selected
              ? Col(Tokens().colors.on_primary)
              : (is_today ? Col(Tokens().colors.primary)
                          : (col == 0 ? Hex(0xDB332A)
                                      : Col(Tokens().colors.on_surface))));
      btn.ClickedSignal().Connect(
          this, [this, ymd](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiClick("calendar.day." + ymd);
            selected_ymd_ = ymd;
            show_all_month_ = false;
            ScheduleRefresh();
          });
      cell.Add(btn);

      // Event color dots (up to 3).
      if (const auto it = dots_by_day.find(ymd); it != dots_by_day.end()) {
        auto dots = StackLayout::New();
        dots.SetOrientation(StackOrientation::HORIZONTAL);
        dots.SetSpacing(3.0f);
        dots.SetRequestedWidth(WRAP_CONTENT);
        dots.SetRequestedHeight(7.0f);
        dots.SetLayoutParams(
            StackLayoutParams::New().SetAlignment(LayoutAlignment::CENTER));
        const size_t n = std::min<size_t>(it->second.size(), 3);
        for (size_t i = 0; i < n; ++i) {
          auto dot = Dali::Ui::View::New();
          dot.SetRequestedWidth(6.0f);
          dot.SetRequestedHeight(6.0f);
          dot.SetCornerRadius(3.0f);
          dot.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
          dot.SetBackgroundColor(is_selected ? Hex(0xFFFFFF)
                                             : AccentForColorId(it->second[i]));
          dots.Add(dot);
        }
        cell.Add(dots);
      }

      month_grid_.Add(cell);
    }
  }

  void AddEventCardRow(const calendar_domain::CalendarEvent& ev) {
    auto row = StackLayout::New();
    row.SetOrientation(StackOrientation::HORIZONTAL);
    row.SetSpacing(12.0f);
    row.SetPadding(10.0f, 10.0f, 10.0f, 10.0f);
    row.SetRequestedWidth(MATCH_PARENT);
    row.SetRequestedHeight(WRAP_CONTENT);
    row.SetBackgroundColor(Col(Tokens().colors.surface_variant));
    row.SetCornerRadius(16.0f);
    row.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    row.SetProperty(Dali::Actor::Property::NAME,
                    ("calendar.event." + ev.id).c_str());

    // Color accent bar.
    auto bar = Dali::Ui::View::New();
    bar.SetRequestedWidth(5.0f);
    bar.SetRequestedHeight(46.0f);
    bar.SetCornerRadius(3.0f);
    bar.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    bar.SetBackgroundColor(AccentForColorId(ev.color_id));
    row.Add(bar);

    auto text_col = StackLayout::New();
    text_col.SetOrientation(StackOrientation::VERTICAL);
    text_col.SetSpacing(2.0f);
    text_col.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    auto title = Dali::Ui::Label::New(ev.title.c_str());
    title.SetFontSize(Tokens().typography.body_sp + 1.0f);
    title.SetTextColor(Col(Tokens().colors.on_surface));
    text_col.Add(title);

    std::string meta =
        calendar_domain::CalendarModel::ExtractDatePart(ev.start_date) +
        "  ·  " + FormatTimeRange(ev);
    if (!ev.location.empty()) {
      meta += "  ·  " + ev.location;
    }
    if (ev.alarms && !ev.alarms->empty()) {
      meta += "  ·  " + std::to_string((*ev.alarms)[0].minutes_before) + "m";
    }
    auto sub = Dali::Ui::Label::New(meta.c_str());
    sub.SetFontSize(Tokens().typography.caption_sp);
    sub.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    text_col.Add(sub);
    row.Add(text_col);

    auto del_btn = MakePillButton("Delete", false, [this, id = ev.id]() {
      model_->DeleteEvent(id);
      scaffold_->SetStatusText("Deleted: " + id);
      ScheduleRefresh();
    });
    del_btn.SetLayoutParams(
        StackLayoutParams::New().SetAlignment(LayoutAlignment::CENTER));
    row.Add(del_btn);

    agenda_card_->AddChild(row);
  }

  void RefreshContent() {
    if (!model_ || !agenda_card_ || !month_grid_) {
      return;
    }
    if (month_toggle_btn_) {
      month_toggle_btn_.SetText(show_all_month_ ? "Selected Day"
                                                : "Full Month Agenda");
    }

    const auto month_events = model_->EventsForMonth(view_year_, view_month_);
    std::unordered_map<std::string, std::vector<std::string>> dots;
    for (const auto& ev : month_events) {
      dots[calendar_domain::CalendarModel::ExtractDatePart(ev.start_date)]
          .push_back(ev.color_id);
    }
    RebuildMonthGrid(dots);

    std::vector<calendar_domain::CalendarEvent> shown;
    const std::string q_low = ToLower(search_query_);
    if (!q_low.empty() || show_all_month_) {
      for (const auto& ev : month_events) {
        if (q_low.empty() ||
            ToLower(ev.title + " " + ev.note + " " + ev.location).find(q_low) !=
                std::string::npos) {
          shown.push_back(ev);
        }
      }
    } else {
      shown = model_->EventsForDate(selected_ymd_);
    }

    agenda_card_->ClearItems();
    for (const auto& ev : shown) {
      AddEventCardRow(ev);
    }
    if (shown.empty()) {
      oneui_dali::OneUiEmptyState empty(
          Tokens(), "No events",
          q_low.empty() ? "Add an event above or via Calendar_AddEvent."
                        : "No events matched your search.");
      agenda_card_->AddChild(empty.Root());
    }

    scaffold_->SetSubtitle(selected_ymd_ + "  |  " +
                           std::to_string(model_->EventCount()) +
                           " event(s)  |  Last: " + model_->LastAction());

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register(
        {"calendar.month.grid",
         "",
         "CalendarGrid",
         "Interactive month calendar grid",
         {24, 150, 490, 390},
         {24, 150, 490, 390},
         false,
         true,
         MonthName(view_month_) + " " + std::to_string(view_year_),
         "grid",
         selected_ymd_,
         ""});
    ViewRegistry().Register({"calendar.agenda.list",
                             "",
                             "AgendaList",
                             "Events for selected date or month",
                             {530, 210, 470, 480},
                             {530, 210, 470, 480},
                             true,
                             true,
                             "Agenda",
                             "list",
                             std::to_string(shown.size()) + " events",
                             ""});
    ViewRegistry().Register({"calendar.search",
                             "",
                             "SearchBar",
                             "Search calendar events",
                             {24, 96, 976, 44},
                             {24, 96, 976, 44},
                             false,
                             true,
                             "Search",
                             "searchbox",
                             search_query_,
                             ""});
  }

  std::unique_ptr<calendar_domain::CalendarModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiSearchBar> search_bar_;
  Dali::Ui::TextButton month_toggle_btn_;
  StackLayout split_container_;
  StackLayout month_pane_;
  StackLayout agenda_pane_;
  Dali::Ui::Label month_title_label_;
  GridLayout month_grid_;
  Dali::Ui::InputField add_input_;
  std::unique_ptr<oneui_dali::OneUiCard> agenda_card_;

  std::string today_ymd_;
  std::string selected_ymd_;
  int view_year_ = 2026;
  int view_month_ = 12;
  bool show_all_month_ = false;
  std::string search_query_;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  CalendarUiApp app(argc, argv);
  return app.Run();
}
