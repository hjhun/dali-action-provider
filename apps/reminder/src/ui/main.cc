#include <dali-ui-components/public-api/check-box.h>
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

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "action_common/oneui_app_base.h"
#include "action_common/trace_log.h"
#include "model/reminder_model.h"
#include "oneui_dali/components.h"
#include "provider/reminder_fg_provider.h"
#include "provider/reminder_view_provider.h"

namespace {

constexpr const char* kPkgId = "org.tizen.dali.reminder";
constexpr const char* kLogTag = "DALI_REMINDER_UI";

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

std::pair<std::string, UiColor> PriorityBadge(const std::string& prio) {
  if (prio == "high") return {"HIGH", Hex(0xDB332A)};
  if (prio == "low") return {"LOW", Hex(0x0381FE)};
  return {"MED", Hex(0xF59E0B)};
}

std::string FilterTitle(const std::string& filter) {
  if (filter == "today") return "Today";
  if (filter == "scheduled") return "Scheduled";
  if (filter == "completed") return "Completed";
  return "All Reminders";
}

class ReminderUiApp final : public action_common::OneUiAppBase,
                            public Dali::ConnectionTracker {
 public:
  ReminderUiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight),
        alive_(std::make_shared<std::atomic<bool>>(true)) {
    ConfigureOneUi();
  }

  ~ReminderUiApp() override { alive_->store(false); }

 protected:
  bool OnUiCreate() override {
    model_ = std::make_unique<reminder_domain::ReminderModel>(Store());
    if (!model_->EnsureSeeded()) {
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed ReminderModel");
      return false;
    }

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "Reminder", "Tasks & Smart Alerts");

    // Populate filter sidebar before BindWindowResize so ApplyMetrics shows it.
    BuildSidebar();

    search_bar_ = std::make_unique<oneui_dali::OneUiSearchBar>(
        Tokens(), "Search reminders");
    search_bar_->Field().TextChangedSignal().Connect(
        this, [this](Dali::Ui::View) {
          if (search_bar_) {
            search_query_ = search_bar_->Text();
            ScheduleRefresh();
          }
        });
    scaffold_->Content().Add(search_bar_->Root());

    // Quick-Add card with priority selector.
    auto add_card = StackLayout::New();
    add_card.SetOrientation(StackOrientation::HORIZONTAL);
    add_card.SetSpacing(8.0f);
    add_card.SetBackgroundColor(Col(Tokens().colors.surface));
    add_card.SetCornerRadius(Tokens().radii.card_dp);
    add_card.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    add_card.SetPadding(14.0f, 14.0f, 8.0f, 8.0f);
    add_card.SetRequestedWidth(MATCH_PARENT);
    add_card.SetRequestedHeight(52.0f);

    add_input_ = Dali::Ui::InputField::New();
    add_input_.SetPlaceholder("Add a new reminder...");
    add_input_.SetTextColor(Col(Tokens().colors.on_surface));
    add_input_.SetRequestedWidth(MATCH_PARENT);
    add_input_.SetRequestedHeight(WRAP_CONTENT);
    add_input_.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));
    add_card.Add(add_input_);

    priority_btn_ = MakePillButton("MED", false, [this]() {
      if (new_priority_ == "high") {
        new_priority_ = "medium";
      } else if (new_priority_ == "medium") {
        new_priority_ = "low";
      } else {
        new_priority_ = "high";
      }
      const auto [label, color] = PriorityBadge(new_priority_);
      priority_btn_.SetText(label.c_str());
      priority_btn_.SetTextColor(color);
    });
    priority_btn_.SetTextColor(Hex(0xF59E0B));
    add_card.Add(priority_btn_);

    add_card.Add(MakePillButton("+ Add", true, [this]() {
      if (!add_input_) return;
      const std::string title(add_input_.GetText().CStr());
      if (title.empty()) {
        scaffold_->SetStatusText("Enter a reminder title");
        return;
      }
      reminder_domain::ReminderItem in;
      in.title = title;
      in.state = "To-do";
      in.due_date =
          reminder_domain::ReminderModel::TodayDateString() + "T18:00:00Z";
      in.priority = new_priority_;
      in.category_id = "personal";
      in.category_name = "Personal";
      reminder_domain::ReminderItem created;
      const auto r = model_->Add(in, created);
      if (r.success) {
        add_input_.SetText("");
        scaffold_->SetStatusText("Added: " + created.title);
      } else {
        scaffold_->SetStatusText(r.reason);
      }
      ScheduleRefresh();
    }));
    scaffold_->Content().Add(add_card);

    list_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "All Reminders");
    scaffold_->Content().Add(list_card_->Root());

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
              std::make_unique<reminder_domain::ReminderModel>(worker_store));
          set->Keep(
                 std::make_unique<rpc_port::implview::stub::TizenActionView>())
              .Listen(std::make_shared<reminder_domain::ReminderViewFactory>(
                  ViewRegistry()));
          set->Keep(std::make_unique<
                        rpc_port::implreminder::stub::TizenActionReminder>())
              .Listen(std::make_shared<reminder_domain::ReminderFgFactory>(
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
               "External StateStore update detected; refreshing Reminder UI");
    ScheduleRefresh();
  }

  void OnLocaleUpdated() override { ScheduleRefresh(); }

 private:
  struct IdleRefreshCtx {
    std::shared_ptr<std::atomic<bool>> alive;
    ReminderUiApp* self;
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
          if (on_click) on_click();
        });
    return btn;
  }

  void BuildSidebar() {
    auto nav = scaffold_->NavContainer();
    while (nav.GetChildCount() > 0) {
      nav.Remove(nav.GetChildAt(0));
    }
    const auto counts = model_->Counts();

    auto hdr = Dali::Ui::Label::New("Filters");
    hdr.SetFontSize(Tokens().typography.caption_sp + 1.0f);
    hdr.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    hdr.SetMargin(Tokens().spacing.sm_dp, 0.0f, Tokens().spacing.sm_dp,
                  Tokens().spacing.xs_dp);
    nav.Add(hdr);

    struct FilterEntry {
      std::string id;
      std::string label;
      int count;
    };
    const std::vector<FilterEntry> filters = {
        {"today", "Today", counts.today},
        {"scheduled", "Scheduled", counts.scheduled},
        {"completed", "Completed", counts.completed},
        {"all", "All", counts.all},
    };

    for (const auto& f : filters) {
      const bool active = (active_filter_ == f.id);
      const std::string text = f.label + "  (" + std::to_string(f.count) + ")";
      auto btn = Dali::Ui::TextButton::New(text.c_str());
      btn.SetRequestedWidth(MATCH_PARENT);
      btn.SetRequestedHeight(46.0f);
      btn.SetFontSize(Tokens().typography.body_sp);
      btn.SetPadding(14.0f, 14.0f, 8.0f, 8.0f);
      btn.SetHorizontalAlignment(LayoutAlignment::START);
      btn.SetVerticalAlignment(LayoutAlignment::CENTER);
      btn.SetCornerRadius(Tokens().radii.button_dp);
      btn.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
      btn.SetTextColor(
          Col(active ? Tokens().colors.primary : Tokens().colors.on_surface));
      btn.SetBackgroundColor(Col(active ? Tokens().colors.primary_container
                                        : Tokens().colors.surface));
      btn.SetProperty(Dali::Actor::Property::NAME,
                      ("reminder.filter." + f.id).c_str());
      btn.ClickedSignal().Connect(
          this, [this, fid = f.id](Dali::Ui::View, Dali::Ui::InputEvent) {
            action_common::TraceUiNav("reminder.filter." + fid);
            active_filter_ = fid;
            ScheduleRefresh();
          });
      nav.Add(btn);
    }
  }

  void AddReminderRow(const reminder_domain::ReminderItem& it) {
    const bool done = reminder_domain::ReminderModel::IsDoneState(it.state);
    auto row = StackLayout::New();
    row.SetOrientation(StackOrientation::HORIZONTAL);
    row.SetSpacing(10.0f);
    row.SetPadding(10.0f, 10.0f, 10.0f, 10.0f);
    row.SetRequestedWidth(MATCH_PARENT);
    row.SetRequestedHeight(WRAP_CONTENT);
    row.SetMinimumHeight(58.0f);
    row.SetProperty(Dali::Actor::Property::NAME,
                    ("reminder.item." + it.id).c_str());

    // Interactive CheckBox completion toggle.
    auto cb = Dali::Ui::CheckBox::New();
    cb.SetSelected(done);
    cb.SetLayoutParams(
        StackLayoutParams::New().SetAlignment(LayoutAlignment::CENTER));
    const std::string id = it.id;
    cb.SelectionChangedSignal().Connect(
        this,
        [this, id, done](Dali::Ui::View, bool selected, Dali::Ui::InputEvent) {
          if (in_refresh_ || selected == done) return;
          action_common::TraceUiCheckbox("reminder.item." + id, selected);
          reminder_domain::ReminderPatch p;
          p.id = id;
          p.state = selected ? "Done" : "To-do";
          reminder_domain::ReminderItem updated;
          model_->Update(p, updated);
          scaffold_->SetStatusText(updated.title + " -> " + updated.state);
          ScheduleRefresh();
        });
    row.Add(cb);

    auto text_col = StackLayout::New();
    text_col.SetOrientation(StackOrientation::VERTICAL);
    text_col.SetSpacing(2.0f);
    text_col.SetLayoutParams(StackLayoutParams::New().SetWeight(1.0f));

    auto title = Dali::Ui::Label::New(it.title.c_str());
    title.SetFontSize(Tokens().typography.body_sp + 1.0f);
    title.SetTextColor(Col(done ? Tokens().colors.on_surface_secondary
                                : Tokens().colors.on_surface));
    text_col.Add(title);

    std::string meta = it.category_name;
    if (!it.due_date.empty()) {
      meta += "  ·  " +
              reminder_domain::ReminderModel::ExtractDatePart(it.due_date);
      if (!it.is_all_day && it.due_date.size() >= 16) {
        meta += " " + it.due_date.substr(11, 5);
      }
    }
    if (!it.note.empty()) {
      meta += "  ·  " + it.note;
    }
    auto sub = Dali::Ui::Label::New(meta.c_str());
    sub.SetFontSize(Tokens().typography.caption_sp);
    sub.SetTextColor(Col(Tokens().colors.on_surface_secondary));
    text_col.Add(sub);
    row.Add(text_col);

    // Priority badge pill.
    const auto [badge_text, badge_color] = PriorityBadge(it.priority);
    auto badge = Dali::Ui::Label::New(badge_text.c_str());
    badge.SetFontSize(Tokens().typography.caption_sp - 1.0f);
    badge.SetTextColor(Hex(0xFFFFFF));
    badge.SetBackgroundColor(done ? Col(Tokens().colors.switch_track_off)
                                  : badge_color);
    badge.SetCornerRadius(10.0f);
    badge.SetCornerRadiusPolicy(CornerRadiusPolicy::ABSOLUTE);
    badge.SetPadding(8.0f, 8.0f, 3.0f, 3.0f);
    badge.SetLayoutParams(
        StackLayoutParams::New().SetAlignment(LayoutAlignment::CENTER));
    row.Add(badge);

    auto del = MakePillButton("Delete", false, [this, id]() {
      model_->Delete(id);
      scaffold_->SetStatusText("Deleted: " + id);
      ScheduleRefresh();
    });
    del.SetLayoutParams(
        StackLayoutParams::New().SetAlignment(LayoutAlignment::CENTER));
    row.Add(del);

    list_card_->AddChild(row);
  }

  void RefreshContent() {
    if (!model_ || !list_card_) return;
    in_refresh_ = true;
    BuildSidebar();

    const auto counts = model_->Counts();
    scaffold_->SetSubtitle(FilterTitle(active_filter_) + "  |  " +
                           std::to_string(counts.today) + " today, " +
                           std::to_string(counts.completed) +
                           " done  |  Last: " + model_->LastAction());

    const auto items = model_->ListForFilter(active_filter_, search_query_);
    list_card_->ClearItems();
    for (const auto& it : items) {
      AddReminderRow(it);
    }
    if (items.empty()) {
      oneui_dali::OneUiEmptyState empty(
          Tokens(), "All caught up",
          "No reminders in this filter. Add one above!");
      list_card_->AddChild(empty.Root());
    }

    // Publish the rebuilt list atomically to TIDL worker-thread readers.
    const auto view_rebuild = ViewRegistry().Rebuild();
    ViewRegistry().Clear();
    ViewRegistry().Register({"reminder.sidebar",
                             "",
                             "NavigationRail",
                             "Reminder filter sidebar",
                             {24, 96, 220, 620},
                             {24, 96, 220, 620},
                             false,
                             true,
                             "Filters",
                             "navigation",
                             active_filter_,
                             ""});
    ViewRegistry().Register({"reminder.search",
                             "",
                             "SearchBar",
                             "Search reminders",
                             {268, 96, 720, 44},
                             {268, 96, 720, 44},
                             false,
                             true,
                             "Search",
                             "searchbox",
                             search_query_,
                             ""});
    ViewRegistry().Register({"reminder.list",
                             "",
                             "Card",
                             "Filtered reminder items",
                             {268, 220, 720, 480},
                             {268, 220, 720, 480},
                             true,
                             true,
                             FilterTitle(active_filter_),
                             "list",
                             std::to_string(items.size()) + " items",
                             ""});
    in_refresh_ = false;
  }

  std::unique_ptr<reminder_domain::ReminderModel> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiSearchBar> search_bar_;
  Dali::Ui::InputField add_input_;
  Dali::Ui::TextButton priority_btn_;
  std::unique_ptr<oneui_dali::OneUiCard> list_card_;

  std::string active_filter_ = "all";
  std::string new_priority_ = "medium";
  std::string search_query_;
  bool in_refresh_ = false;
  std::atomic<bool> refresh_pending_{false};
  std::shared_ptr<std::atomic<bool>> alive_;
};

}  // namespace

int main(int argc, char** argv) {
  ReminderUiApp app(argc, argv);
  return app.Run();
}
