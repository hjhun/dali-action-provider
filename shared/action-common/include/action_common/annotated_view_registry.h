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

struct ViewQueryResult {
  bool success = false;
  std::string reason;
  std::optional<AnnotatedViewEntry> view;
};

// Thread-safe registry backing Common_Tizen.Action.View_{FindById,
// GetAnnotatedViews, GetFocusedView}.
class AnnotatedViewRegistry {
 public:
  AnnotatedViewRegistry() = default;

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
  mutable std::mutex mutex_;
  std::vector<AnnotatedViewEntry> entries_;
};

}  // namespace action_common
