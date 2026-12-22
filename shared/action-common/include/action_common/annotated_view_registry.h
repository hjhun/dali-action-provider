#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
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

// Where a view is right now. A view that is not shown has empty bounds.
struct LiveViewState {
  ViewBounds screen_bounds;
  ViewBounds window_bounds;
  // Parent steps from the focused view up to this view; 0 when this view has
  // the focus itself, no value when the focus is outside of it.
  std::optional<int> focus_distance;
};

using ViewStateReader = std::function<LiveViewState()>;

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
//
// Entries registered with a ViewStateReader report where the view is at the
// time of the query. Readers hold UI toolkit handles, which are not
// thread-safe, so they are called, copied and destroyed on the UI thread only:
// a query from another thread posts the refresh there and waits for it.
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
  // same id while keeping at most one focused entry. With a reader, bounds and
  // focus of the entry are only the last known state, which starts from the
  // previous entry with this id if there is one.
  bool Register(AnnotatedViewEntry entry, ViewStateReader reader = {});
  bool Unregister(const std::string& id);
  void Clear();

  // Runs a function on the UI thread. It may drop the function at teardown.
  using UiPoster = std::function<void(std::function<void()>)>;
  static constexpr std::chrono::milliseconds kLiveStateTimeout{500};

  // Called on the UI thread, which becomes the only thread to run readers.
  // When it does not answer within timeout, a query returns the last known
  // state. Without this call readers run on the querying thread, which suits
  // single-threaded and headless use.
  void AttachUiThread(UiPoster post,
                      std::chrono::milliseconds timeout = kLiveStateTimeout);
  // Releases waiting queries; later ones return the last known state.
  void DetachUiThread();

  // Marks the given view id as focused and clears focus from all others.
  // Passing empty id clears focus. Returns false if non-empty id is missing.
  bool SetFocused(const std::string& id);

  ViewQueryResult FindById(const std::string& id) const;
  std::vector<AnnotatedViewEntry> GetAnnotatedViews() const;
  ViewQueryResult GetFocusedView() const;
  size_t Size() const;

 private:
  struct Slot {
    AnnotatedViewEntry entry;
    ViewStateReader reader;
  };
  enum class UiState { kNone, kAttached, kDetached };

  void CommitRebuild();
  // Write target: staging_ during a rebuild, else slots_. Caller locks.
  std::vector<Slot>& WritableLocked() {
    return rebuild_depth_ > 0 ? staging_ : slots_;
  }

  // Brings live entries up to date, or gives up after the timeout.
  void Refresh() const;
  // Runs the readers on the calling thread and publishes their results.
  void RunReaders() const;

  mutable std::mutex mutex_;
  mutable std::condition_variable refreshed_;
  mutable std::vector<Slot> slots_;  // Published snapshot.
  std::vector<Slot> staging_;
  int rebuild_depth_ = 0;

  UiState ui_state_ = UiState::kNone;
  UiPoster post_to_ui_;
  std::thread::id ui_thread_;
  std::chrono::milliseconds live_timeout_{kLiveStateTimeout};
};

}  // namespace action_common
