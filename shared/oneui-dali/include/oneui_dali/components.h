#pragma once

#include <functional>
#include <string>

#include "oneui_dali/responsive.h"
#include "oneui_dali/tokens.h"

#ifdef ONEUI_DALI_WITH_DALI
#include <dali-ui-components/public-api/switch.h>
#include <dali-ui-components/public-api/text-button.h>
#include <dali-ui-foundation/public-api/layouts/stack-layout.h>
#include <dali-ui-foundation/public-api/views/scroll/scroll-view.h>
#include <dali-ui-foundation/public-api/views/text-controls/input-field.h>
#include <dali-ui-foundation/public-api/views/text-controls/label.h>
#include <dali-ui-foundation/public-api/views/view.h>
#include <dali/public-api/adaptor-framework/window.h>
#include <dali/public-api/signals/connection-tracker.h>
#endif

namespace oneui_dali {

#ifdef ONEUI_DALI_WITH_DALI

struct OneUiListItemOptions {
  std::string title;
  std::string subtitle;
  std::string value_text;
  bool with_switch = false;
  bool switch_checked = false;
  bool with_chevron = false;
  std::string accessibility_id;
};

// 24dp rounded Samsung One UI group card container.
class OneUiCard {
 public:
  explicit OneUiCard(const OneUiTokens& tokens,
                     const std::string& header_title = {});

  Dali::Ui::StackLayout Root() const { return root_; }
  void AddChild(Dali::Ui::View child);
  void ClearItems();

 private:
  Dali::Ui::StackLayout root_;
  Dali::Ui::StackLayout items_;
  OneUiTokens tokens_;
};

// Single list row inside a OneUiCard (title, subtitle, trailing
// value/switch/chevron).
class OneUiListItem {
 public:
  OneUiListItem(const OneUiTokens& tokens, const OneUiListItemOptions& opts);

  Dali::Ui::View Root() const { return root_; }
  Dali::Ui::Switch Toggle() const { return toggle_; }
  void SetSubtitle(const std::string& text);
  void SetValueText(const std::string& text);
  void SetSwitchChecked(bool checked);
  void BindToggleTrace(Dali::ConnectionTrackerInterface* tracker);

 private:
  Dali::Ui::View root_;
  Dali::Ui::Label title_label_;
  Dali::Ui::Label subtitle_label_;
  Dali::Ui::Label value_label_;
  Dali::Ui::Switch toggle_;
  OneUiTokens tokens_;
  std::string trace_target_;
};

// One UI pill search bar wrapping InputField.
class OneUiSearchBar {
 public:
  OneUiSearchBar(const OneUiTokens& tokens, const std::string& placeholder);

  Dali::Ui::View Root() const { return root_; }
  Dali::Ui::InputField Field() const { return field_; }
  std::string Text() const;

 private:
  Dali::Ui::View root_;
  Dali::Ui::InputField field_;
};

// High-contrast media meter: an opaque track with a weighted fill. Built from
// StackLayouts so the fill stays visible on dark cards, and SetRatio() updates
// the fill in place instead of rebuilding the card.
class OneUiMeterBar {
 public:
  OneUiMeterBar(float ratio, const MeterPalette& palette,
                float thickness_dp = 8.0f);

  Dali::Ui::View Root() const { return track_; }
  float Ratio() const { return ratio_; }
  void SetRatio(float ratio);

 private:
  Dali::Ui::StackLayout track_;
  Dali::Ui::StackLayout fill_;
  Dali::Ui::StackLayout rest_;
  float ratio_ = 0.0f;
};

// Centered empty-state placeholder.
class OneUiEmptyState {
 public:
  OneUiEmptyState(const OneUiTokens& tokens, const std::string& title,
                  const std::string& subtitle);
  Dali::Ui::View Root() const { return root_; }

 private:
  Dali::Ui::StackLayout root_;
};

// Responsive One UI Scaffold: header, navigation placeholder, scrollable body,
// reacting automatically to Window::ResizeSignal.
class OneUiScaffold : public Dali::ConnectionTracker {
 public:
  OneUiScaffold(const OneUiTokens& tokens, const std::string& title,
                const std::string& subtitle = {});

  Dali::Ui::View Root() const { return root_; }
  Dali::Ui::StackLayout Header() const { return header_; }
  Dali::Ui::StackLayout Content() const { return content_; }
  Dali::Ui::StackLayout NavContainer() const { return nav_container_; }

  void SetTitle(const std::string& title);
  void SetSubtitle(const std::string& subtitle);
  void SetStatusText(const std::string& status);
  void AddActionControl(Dali::Ui::View control);

  void ApplyMetrics(const ResponsiveMetrics& metrics);
  void BindWindowResize(
      Dali::Window window,
      std::function<void(const ResponsiveMetrics&)> on_resize = {});

 private:
  OneUiTokens tokens_;
  Dali::Ui::StackLayout root_;
  Dali::Ui::StackLayout header_;
  Dali::Ui::Label title_label_;
  Dali::Ui::Label subtitle_label_;
  Dali::Ui::Label status_label_;
  Dali::Ui::StackLayout action_bar_;
  Dali::Ui::StackLayout body_row_;
  Dali::Ui::StackLayout nav_container_;
  Dali::Ui::ScrollView scroll_view_;
  Dali::Ui::StackLayout content_;
  ResponsiveTracker tracker_;
};

#endif  // ONEUI_DALI_WITH_DALI

}  // namespace oneui_dali
