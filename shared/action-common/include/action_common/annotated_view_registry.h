#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace action_common {

struct ViewBounds {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
};

struct AnnotatedViewEntry {
  std::string id;
  std::string extra;
  std::string type;
  std::string description;
  ViewBounds screen_bounds;
  ViewBounds window_bounds;
  bool is_focused = false;
  bool is_enabled = true;
  std::string annotation_name;
  std::string annotation_role;
  std::string annotation_value;
  std::string annotation_state;
};

// Canonical Common_View roles (ARIA-aligned) so an agent can plan by role
// across all apps: button, switch, checkbox, slider, textbox, searchbox,
// list, listitem, grid, navigation, tab, tablist, dialog, image, chart,
// media, region, banner, status, toolbar.
bool IsCanonicalViewRole(const std::string& role);

// Default interaction hint for a canonical role, published in the view's
// "extra" field when the app supplies none (e.g. "hint=type_text,submit").
std::string DefaultActionHint(const std::string& role);

struct ViewQueryResult {
  bool success = false;
  std::string reason;
  std::optional<AnnotatedViewEntry> view;
};

// Thread-safe registry backing Common_Tizen.Action.View_{FindById,
// GetAnnotatedViews, GetFocusedView}.
//
// The UI thread writes; TIDL worker threads read. A UI refresh that rebuilds
// the whole list must use Rebuild() so readers never observe the transient
// empty or partial list between Clear() and the last Register().
class AnnotatedViewRegistry {
 public:
  // Stages Clear()/Register()/Unregister()/SetFocused() made while alive and
  // publishes them atomically when destroyed. Owner (UI) thread only.
  class RebuildScope {
   public:
    explicit RebuildScope(AnnotatedViewRegistry* registry);
    ~RebuildScope();
    RebuildScope(RebuildScope&& other) noexcept;
    RebuildScope(const RebuildScope&) = delete;
    RebuildScope& operator=(const RebuildScope&) = delete;
    RebuildScope& operator=(RebuildScope&&) = delete;

   private:
    AnnotatedViewRegistry* registry_;
  };

  AnnotatedViewRegistry() = default;

  [[nodiscard]] RebuildScope Rebuild();

  // Returns false if entry.id is empty. Overwrites an existing entry with the
  // same id while keeping at most one focused entry.
  bool Register(AnnotatedViewEntry entry);
  bool Unregister(const std::string& id);
  void Clear();

  // Marks the given view id as focused and clears focus from all others.
  // Passing empty id clears focus. Returns false if non-empty id is missing.
  bool SetFocused(const std::string& id);

  ViewQueryResult FindById(const std::string& id) const;
  std::vector<AnnotatedViewEntry> GetAnnotatedViews() const;
  ViewQueryResult GetFocusedView() const;
  size_t Size() const;

 private:
  void CommitRebuild();
  // Write target: staging_ during a rebuild, else entries_. Caller locks.
  std::vector<AnnotatedViewEntry>& WritableLocked() {
    return rebuild_depth_ > 0 ? staging_ : entries_;
  }

  mutable std::mutex mutex_;
  std::vector<AnnotatedViewEntry> entries_;  // Published snapshot.
  std::vector<AnnotatedViewEntry> staging_;
  int rebuild_depth_ = 0;
};

}  // namespace action_common
