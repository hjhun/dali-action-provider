#include "action_common/annotated_view_registry.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>
#include <utility>

#include "action_common/trace_log.h"

namespace action_common {
namespace {

auto MatchId(const std::string& id) {
  return [&id](const auto& slot) { return slot.entry.id == id; };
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
  if (rebuild_depth_++ == 0) staging_ = slots_;
  return RebuildScope(this);
}

void AnnotatedViewRegistry::CommitRebuild() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (rebuild_depth_ == 0 || --rebuild_depth_ > 0) return;
  slots_.swap(staging_);
  staging_.clear();
}

void AnnotatedViewRegistry::AttachUiThread(UiPoster post,
                                           std::chrono::milliseconds timeout) {
  std::lock_guard<std::mutex> lock(mutex_);
  ui_state_ = UiState::kAttached;
  post_to_ui_ = std::move(post);
  ui_thread_ = std::this_thread::get_id();
  live_timeout_ = timeout;
}

void AnnotatedViewRegistry::DetachUiThread() {
  std::lock_guard<std::mutex> lock(mutex_);
  ui_state_ = UiState::kDetached;
  post_to_ui_ = nullptr;
  refreshed_.notify_all();
}

void AnnotatedViewRegistry::Refresh() const {
  UiPoster post;
  std::chrono::milliseconds timeout{0};
  {
    std::lock_guard<std::mutex> lock(mutex_);
    const bool live =
        std::any_of(slots_.begin(), slots_.end(),
                    [](const Slot& slot) { return slot.reader != nullptr; });
    if (!live || ui_state_ == UiState::kDetached) return;
    if (ui_state_ == UiState::kAttached &&
        std::this_thread::get_id() != ui_thread_) {
      post = post_to_ui_;
      timeout = live_timeout_;
    }
  }
  if (!post) {
    RunReaders();
    return;
  }

  auto done = std::make_shared<bool>(false);  // Guarded by mutex_.
  post([this, done] {
    RunReaders();
    std::lock_guard<std::mutex> lock(mutex_);
    *done = true;
    refreshed_.notify_all();
  });
  bool in_time = false;
  {
    std::unique_lock<std::mutex> lock(mutex_);
    in_time = refreshed_.wait_for(lock, timeout, [this, &done] {
      return *done || ui_state_ != UiState::kAttached;
    });
  }
  if (!in_time) TraceWarnErr("view_state_err", "registry", "ui_busy");
}

void AnnotatedViewRegistry::RunReaders() const {
  std::vector<std::pair<std::string, ViewStateReader>> readers;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& slot : slots_) {
      if (slot.reader) readers.emplace_back(slot.entry.id, slot.reader);
    }
  }

  // Readers call into the UI toolkit, so they run without the lock.
  std::vector<LiveViewState> states;
  states.reserve(readers.size());
  std::optional<size_t> focused;  // The innermost view around the focus.
  for (const auto& [id, reader] : readers) {
    states.push_back(reader());
    const auto& distance = states.back().focus_distance;
    if (distance &&
        (!focused || *distance < *states[*focused].focus_distance)) {
      focused = states.size() - 1;
    }
  }

  std::lock_guard<std::mutex> lock(mutex_);
  for (size_t i = 0; i < readers.size(); ++i) {
    auto it =
        std::find_if(slots_.begin(), slots_.end(), MatchId(readers[i].first));
    if (it == slots_.end()) continue;
    it->entry.screen_bounds = states[i].screen_bounds;
    it->entry.window_bounds = states[i].window_bounds;
    it->entry.is_focused = false;
  }
  if (!focused) return;
  for (auto& slot : slots_) {
    slot.entry.is_focused = slot.entry.id == readers[*focused].first;
  }
}

bool AnnotatedViewRegistry::Register(AnnotatedViewEntry entry,
                                     ViewStateReader reader) {
  if (entry.id.empty()) {
    return false;
  }
  if (entry.extra.empty()) {
    entry.extra = DefaultActionHint(entry.annotation_role);
  }
  std::lock_guard<std::mutex> lock(mutex_);
  if (reader) {
    // Published slots survive a Clear() inside a rebuild.
    auto known = std::find_if(slots_.begin(), slots_.end(), MatchId(entry.id));
    if (known != slots_.end()) {
      entry.screen_bounds = known->entry.screen_bounds;
      entry.window_bounds = known->entry.window_bounds;
      entry.is_focused = known->entry.is_focused;
    }
  }
  auto& slots = WritableLocked();
  if (entry.is_focused) {
    for (auto& existing : slots) {
      existing.entry.is_focused = false;
    }
  }
  auto it = std::find_if(slots.begin(), slots.end(), MatchId(entry.id));
  Slot slot{std::move(entry), std::move(reader)};
  if (it != slots.end()) {
    *it = std::move(slot);
  } else {
    slots.push_back(std::move(slot));
  }
  return true;
}

bool AnnotatedViewRegistry::Unregister(const std::string& id) {
  if (id.empty()) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mutex_);
  auto& slots = WritableLocked();
  auto it = std::find_if(slots.begin(), slots.end(), MatchId(id));
  if (it == slots.end()) {
    return false;
  }
  slots.erase(it);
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
    auto& slots = WritableLocked();
    if (id.empty() || std::any_of(slots.begin(), slots.end(), MatchId(id))) {
      for (auto& slot : slots) {
        slot.entry.is_focused = !id.empty() && slot.entry.id == id;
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
  Refresh();
  size_t available = 0;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(slots_.begin(), slots_.end(), MatchId(id));
    if (it != slots_.end()) return {true, "", it->entry};
    available = slots_.size();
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
  Refresh();
  std::lock_guard<std::mutex> lock(mutex_);
  std::vector<AnnotatedViewEntry> entries;
  entries.reserve(slots_.size());
  for (const auto& slot : slots_) entries.push_back(slot.entry);
  return entries;
}

ViewQueryResult AnnotatedViewRegistry::GetFocusedView() const {
  Refresh();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = std::find_if(slots_.begin(), slots_.end(), [](const Slot& slot) {
      return slot.entry.is_focused;
    });
    if (it != slots_.end()) return {true, "", it->entry};
  }
  return {false,
          "No view is currently focused. Call View_GetAnnotatedViews and "
          "act on a view by id.",
          std::nullopt};
}

size_t AnnotatedViewRegistry::Size() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return slots_.size();
}

}  // namespace action_common
