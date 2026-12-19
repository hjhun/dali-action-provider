#pragma once

#include <functional>

namespace oneui_dali {

enum class Breakpoint {
  kCompact,   // width < 600dp (portrait mobile)
  kMedium,    // 600dp <= width < 1024dp (tablet / default 1024x768 @ >160dpi)
  kExpanded,  // width >= 1024dp (FHD / TV / widescreen)
};

enum class NavigationMode {
  kBottomBar,
  kNavRail,
  kSideNav,
};

struct ResponsiveMetrics {
  int width_px = 1024;
  int height_px = 768;
  float dpi = 160.0f;
  float width_dp = 1024.0f;
  float height_dp = 768.0f;
  float scale = 1.0f;
  Breakpoint breakpoint = Breakpoint::kExpanded;
  NavigationMode navigation = NavigationMode::kSideNav;
  int columns = 2;
  float horizontal_padding_dp = 24.0f;
  float card_gap_dp = 16.0f;
  float max_content_width_dp = 1200.0f;
  bool dpad_focus_ring = true;

  static ResponsiveMetrics Compute(int width_px, int height_px,
                                   float dpi = 160.0f);

  float DpToPx(float dp) const { return dp * scale; }
  float PxToDp(float px) const { return scale > 0.0f ? px / scale : px; }

  bool operator==(const ResponsiveMetrics& o) const {
    return width_px == o.width_px && height_px == o.height_px &&
           breakpoint == o.breakpoint && navigation == o.navigation &&
           columns == o.columns;
  }
  bool operator!=(const ResponsiveMetrics& o) const { return !(*this == o); }
};

class ResponsiveTracker {
 public:
  using Callback = std::function<void(const ResponsiveMetrics&)>;

  explicit ResponsiveTracker(int width_px = 1024, int height_px = 768,
                             float dpi = 160.0f);

  const ResponsiveMetrics& Current() const { return current_; }
  void SetOnChanged(Callback cb) { on_changed_ = std::move(cb); }

  // Returns true if width/height/dpi changed the metrics.
  bool Update(int width_px, int height_px, float dpi = -1.0f);

 private:
  ResponsiveMetrics current_;
  Callback on_changed_;
};

}  // namespace oneui_dali
