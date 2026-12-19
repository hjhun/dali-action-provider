#include "action_common/annotated_view_registry.h"

#include <algorithm>

#include "action_common/trace_log.h"

namespace action_common {

bool AnnotatedViewRegistry::Register(AnnotatedViewEntry entry) {
  if (entry.id.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (entry.is_focused) {
    for (auto& existing : entries_) {
      existing.is_focused = false;
    }
  }
  auto it = std::find_if(
      entries_.begin(), entries_.end(),
      [&](const AnnotatedViewEntry& e) { return e.id == entry.id; });
  if (it != entries_.end()) {
    *it = std::move(entry);
  } else {
    entries_.push_back(std::move(entry));
  }
  return true;
}

bool AnnotatedViewRegistry::Unregister(const std::string& id) {
  if (id.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  auto it =
      std::find_if(entries_.begin(), entries_.end(),
                   [&](const AnnotatedViewEntry& e) { return e.id == id; });
  if (it == entries_.end()) {
    return false;
  }
  entries_.erase(it);
  return true;
}

void AnnotatedViewRegistry::Clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  entries_.clear();
}

bool AnnotatedViewRegistry::SetFocused(const std::string& id) {
  bool ok = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (id.empty()) {
      for (auto& e : entries_) {
        e.is_focused = false;
      }
      ok = true;
    } else {
      auto it =
          std::find_if(entries_.begin(), entries_.end(),
                       [&](const AnnotatedViewEntry& e) { return e.id == id; });
      if (it != entries_.end()) {
        for (auto& e : entries_) {
          e.is_focused = (e.id == id);
        }
        ok = true;
      }
    }
  }
  if (ok) {
    TraceOk("ui_focus_changed", id.empty() ? "none" : id, "source=registry");
  }
  return ok;
}

ViewQueryResult AnnotatedViewRegistry::FindById(const std::string& id) const {
  if (id.empty()) {
    TraceWarnErr("action_err", "View_FindById", "empty_view_id");
    return {false, "View id must not be empty", std::nullopt};
  }
  std::lock_guard<std::mutex> lock(mutex_);
  auto it =
      std::find_if(entries_.begin(), entries_.end(),
                   [&](const AnnotatedViewEntry& e) { return e.id == id; });
  if (it == entries_.end()) {
    TraceWarnErr("action_err", "View_FindById", "not_found=" + id);
    return {false, "View not found: " + id, std::nullopt};
  }
  return {true, "", *it};
}

std::vector<AnnotatedViewEntry> AnnotatedViewRegistry::GetAnnotatedViews()
    const {
  std::lock_guard<std::mutex> lock(mutex_);
  return entries_;
}

ViewQueryResult AnnotatedViewRegistry::GetFocusedView() const {
  std::lock_guard<std::mutex> lock(mutex_);
  auto it =
      std::find_if(entries_.begin(), entries_.end(),
                   [](const AnnotatedViewEntry& e) { return e.is_focused; });
  if (it == entries_.end()) {
    return {false, "No view is currently focused", std::nullopt};
  }
  return {true, "", *it};
}

size_t AnnotatedViewRegistry::Size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return entries_.size();
}

}  // namespace action_common
