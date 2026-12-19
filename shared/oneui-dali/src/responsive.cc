#include "oneui_dali/responsive.h"

#include <algorithm>
#include <cmath>

namespace oneui_dali {
namespace {

constexpr float kBaselineDpi = 160.0f;
constexpr float kCompactMaxDp = 600.0f;
constexpr float kMediumMaxDp = 1024.0f;

}  // namespace

ResponsiveMetrics ResponsiveMetrics::Compute(int width_px, int height_px,
                                             float dpi) {
  ResponsiveMetrics m;
  m.width_px = std::max(1, width_px);
  m.height_px = std::max(1, height_px);
  m.dpi = (dpi > 0.0f && std::isfinite(dpi)) ? dpi : kBaselineDpi;
  m.scale = std::max(0.5f, m.dpi / kBaselineDpi);
  m.width_dp = static_cast<float>(m.width_px) / m.scale;
  m.height_dp = static_cast<float>(m.height_px) / m.scale;

  if (m.width_dp < kCompactMaxDp) {
    m.breakpoint = Breakpoint::kCompact;
    m.navigation = NavigationMode::kBottomBar;
    m.columns = 1;
    m.horizontal_padding_dp = 16.0f;
    m.card_gap_dp = 12.0f;
    m.max_content_width_dp = m.width_dp;
    m.dpad_focus_ring = false;
  } else if (m.width_dp < kMediumMaxDp) {
    m.breakpoint = Breakpoint::kMedium;
    m.navigation = NavigationMode::kNavRail;
    m.columns = 2;
    m.horizontal_padding_dp = 24.0f;
    m.card_gap_dp = 16.0f;
    m.max_content_width_dp = 960.0f;
    m.dpad_focus_ring = true;
  } else {
    m.breakpoint = Breakpoint::kExpanded;
    m.navigation = NavigationMode::kSideNav;
    m.columns = m.width_dp >= 1440.0f ? 3 : 2;
    m.horizontal_padding_dp = 32.0f;
    m.card_gap_dp = 20.0f;
    m.max_content_width_dp = 1360.0f;
    m.dpad_focus_ring = true;
  }
  return m;
}

ResponsiveTracker::ResponsiveTracker(int width_px, int height_px, float dpi)
    : current_(ResponsiveMetrics::Compute(width_px, height_px, dpi)) {}

bool ResponsiveTracker::Update(int width_px, int height_px, float dpi) {
  const float effective_dpi = dpi > 0.0f ? dpi : current_.dpi;
  ResponsiveMetrics next =
      ResponsiveMetrics::Compute(width_px, height_px, effective_dpi);
  if (next.width_px == current_.width_px &&
      next.height_px == current_.height_px &&
      std::fabs(next.dpi - current_.dpi) < 0.01f) {
    return false;
  }
  current_ = next;
  if (on_changed_) {
    on_changed_(current_);
  }
  return true;
}

}  // namespace oneui_dali
