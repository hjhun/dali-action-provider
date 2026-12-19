#include "action_common/annotated_view_registry.h"

#include <algorithm>
#include <array>
#include <string_view>
#include <utility>

#include "action_common/trace_log.h"

namespace action_common {
namespace {

auto MatchId(const std::string& id) {
  return [&id](const AnnotatedViewEntry& e) { return e.id == id; };
}

constexpr std::array<std::pair<std::string_view, std::string_view>, 20>
    kRoleHints = {{
        {"button", "hint=activate"},
        {"switch", "hint=toggle"},
        {"checkbox", "hint=toggle"},
        {"slider", "hint=adjust_value,toggle_mute"},
        {"textbox", "hint=type_text,submit"},
        {"searchbox", "hint=type_query,filters_live"},
        {"list", "hint=select_item,scroll"},
        {"listitem", "hint=activate"},
        {"grid", "hint=select_item,scroll"},
        {"navigation", "hint=select_destination"},
        {"tab", "hint=select"},
        {"tablist", "hint=select_tab"},
        {"dialog", "hint=confirm,dismiss"},
        {"image", "hint=inspect"},
        {"chart", "hint=inspect_value"},
        {"media", "hint=play,pause,seek"},
        {"region", "hint=inspect"},
        {"banner", "hint=inspect"},
        {"status", "hint=inspect"},
        {"toolbar", "hint=activate_control"},
    }};

}  // namespace

bool IsCanonicalViewRole(const std::string& role) {
  return std::any_of(kRoleHints.begin(), kRoleHints.end(),
                     [&](const auto& kv) { return kv.first == role; });
}

std::string DefaultActionHint(const std::string& role) {
  for (const auto& [name, hint] : kRoleHints) {
    if (name == role) return std::string(hint);
  }
  return {};
}

AnnotatedViewRegistry::RebuildScope::RebuildScope(
    AnnotatedViewRegistry* registry)
    : registry_(registry) {}

AnnotatedViewRegistry::RebuildScope::~RebuildScope() {
  if (registry_ != nullptr) registry_->CommitRebuild();
}

AnnotatedViewRegistry::RebuildScope::RebuildScope(RebuildScope&& other) noexcept
    : registry_(other.registry_) {
  other.registry_ = nullptr;
}

AnnotatedViewRegistry::RebuildScope AnnotatedViewRegistry::Rebuild() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (rebuild_depth_++ == 0) staging_ = entries_;
  return RebuildScope(this);
}

void AnnotatedViewRegistry::CommitRebuild() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (rebuild_depth_ == 0 || --rebuild_depth_ > 0) return;
  entries_.swap(staging_);
  staging_.clear();
}

bool AnnotatedViewRegistry::Register(AnnotatedViewEntry entry) {
  if (entry.id.empty()) {
    return false;
  }
  if (entry.extra.empty()) {
    entry.extra = DefaultActionHint(entry.annotation_role);
  }
  std::lock_guard<std::mutex> lock(mutex_);
  auto& entries = WritableLocked();
  if (entry.is_focused) {
    for (auto& existing : entries) {
      existing.is_focused = false;
    }
  }
  auto it = std::find_if(entries.begin(), entries.end(), MatchId(entry.id));
  if (it != entries.end()) {
    *it = std::move(entry);
  } else {
    entries.push_back(std::move(entry));
  }
  return true;
}

bool AnnotatedViewRegistry::Unregister(const std::string& id) {
  if (id.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  auto& entries = WritableLocked();
  auto it = std::find_if(entries.begin(), entries.end(), MatchId(id));
  if (it == entries.end()) {
    return false;
  }
  entries.erase(it);
  return true;
}

void AnnotatedViewRegistry::Clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  WritableLocked().clear();
}

bool AnnotatedViewRegistry::SetFocused(const std::string& id) {
  bool ok = false;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto& entries = WritableLocked();
    if (id.empty() ||
        std::any_of(entries.begin(), entries.end(), MatchId(id))) {
      for (auto& e : entries) {
        e.is_focused = !id.empty() && e.id == id;
      }
      ok = true;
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
    return {false,
            "View id must not be empty. Call View_GetAnnotatedViews to list "
            "available view ids.",
            std::nullopt};
  }
  size_t available = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(entries_.begin(), entries_.end(), MatchId(id));
    if (it != entries_.end()) return {true, "", *it};
    available = entries_.size();
  }
  // Trace outside the lock: sinks may re-enter the registry.
  TraceWarnErr("action_err", "View_FindById", "not_found=" + id);
  return {false,
          "View not found: " + id + ". " + std::to_string(available) +
              " view(s) are annotated on the current screen; call "
              "View_GetAnnotatedViews to list their ids.",
          std::nullopt};
}

std::vector<AnnotatedViewEntry> AnnotatedViewRegistry::GetAnnotatedViews()
    const {
  std::lock_guard<std::mutex> lock(mutex_);
  return entries_;
}

ViewQueryResult AnnotatedViewRegistry::GetFocusedView() const {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it =
        std::find_if(entries_.begin(), entries_.end(),
                     [](const AnnotatedViewEntry& e) { return e.is_focused; });
    if (it != entries_.end()) return {true, "", *it};
  }
  return {false,
          "No view is currently focused. Call View_GetAnnotatedViews and "
          "act on a view by id.",
          std::nullopt};
}

size_t AnnotatedViewRegistry::Size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return entries_.size();
}

}  // namespace action_common
