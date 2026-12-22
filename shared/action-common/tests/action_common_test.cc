#include <dlfcn.h>
#include <fcntl.h>
#include <gtest/gtest.h>
#include <poll.h>
#include <sqlite3.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <set>
#include <thread>

#include "action_common/annotated_view_registry.h"
#include "action_common/state_db_path.h"
#include "action_common/state_store.h"
#include "action_common/trace_log.h"

namespace {
std::atomic<bool> poll_fails{false};
}  // namespace

// Fault injection for the statically linked StateWatcher under test.
extern "C" int poll(struct pollfd* fds, nfds_t count, int timeout) {
  if (poll_fails.load()) {
    errno = EINVAL;
    return -1;
  }
  static auto* real =
      reinterpret_cast<decltype(&poll)>(dlsym(RTLD_NEXT, "poll"));
  return real(fds, count, timeout);
}

namespace action_common {
namespace {

template <typename Predicate>
bool WaitUntil(Predicate done, int timeout_ms = 3000) {
  const auto deadline =
      std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
  while (!done()) {
    if (std::chrono::steady_clock::now() > deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  return true;
}

// Stands in for the DALi main loop: runs posted functions on its own thread.
class FakeUiLoop {
 public:
  FakeUiLoop() : thread_([this] { Run(); }) {}
  ~FakeUiLoop() {
    stopping_ = true;
    thread_.join();
  }
  void Post(std::function<void()> fn) {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back(std::move(fn));
  }
  void RunSync(std::function<void()> fn) {
    std::atomic<bool> done{false};
    Post([&] {
      fn();
      done = true;
    });
    WaitUntil([&] { return done.load(); });
  }
  std::thread::id ThreadId() const { return thread_.get_id(); }

 private:
  void Run() {
    while (!stopping_) {
      std::function<void()> fn;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!queue_.empty()) {
          fn = std::move(queue_.front());
          queue_.pop_front();
        }
      }
      if (fn) {
        fn();
      } else {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
      }
    }
  }

  std::mutex mutex_;
  std::deque<std::function<void()>> queue_;
  std::atomic<bool> stopping_{false};
  std::thread thread_;
};

AnnotatedViewEntry Entry(const std::string& id) {
  AnnotatedViewEntry entry;
  entry.id = id;
  return entry;
}

TEST(LiveViewStateTest, QueriesReportTheCurrentBoundsAndFocus) {
  AnnotatedViewRegistry reg;
  LiveViewState hero{{100, 50, 300, 200}, {0, 0, 300, 200}, std::nullopt};
  LiveViewState list{{100, 250, 300, 400}, {0, 200, 300, 400}, 0};
  AnnotatedViewEntry hero_entry = Entry("hero");
  hero_entry.is_focused = true;  // A static claim loses to the live state.
  reg.Register(hero_entry, [&] { return hero; });
  reg.Register(Entry("list"), [&] { return list; });

  auto view = reg.FindById("hero").view;
  ASSERT_TRUE(view.has_value());
  EXPECT_EQ(view->screen_bounds.x, 100);
  EXPECT_EQ(view->screen_bounds.width, 300);
  EXPECT_EQ(view->window_bounds.x, 0);
  EXPECT_FALSE(view->is_focused);
  ASSERT_TRUE(reg.GetFocusedView().success);
  EXPECT_EQ(reg.GetFocusedView().view->id, "list");

  // A relayout and a focus move need no new Register().
  hero = {{10, 20, 900, 80}, {10, 20, 900, 80}, 0};
  list.focus_distance.reset();
  view = reg.FindById("hero").view;
  EXPECT_EQ(view->screen_bounds.width, 900);
  EXPECT_TRUE(view->is_focused);
  EXPECT_EQ(reg.GetFocusedView().view->id, "hero");

  hero.focus_distance.reset();
  EXPECT_FALSE(reg.GetFocusedView().success);
}

TEST(LiveViewStateTest, InnermostViewContainingTheFocusIsFocused) {
  AnnotatedViewRegistry reg;
  reg.Register(Entry("panel"), [] { return LiveViewState{{}, {}, 3}; });
  reg.Register(Entry("card"), [] { return LiveViewState{{}, {}, 1}; });
  int focused = 0;
  for (const auto& view : reg.GetAnnotatedViews()) focused += view.is_focused;
  EXPECT_EQ(focused, 1);
  ASSERT_TRUE(reg.GetFocusedView().success);
  EXPECT_EQ(reg.GetFocusedView().view->id, "card");
}

TEST(LiveViewStateTest, StaticEntriesKeepTheirRegisteredState) {
  AnnotatedViewRegistry reg;
  AnnotatedViewEntry fixed = Entry("fixed");
  fixed.screen_bounds = {1, 2, 3, 4};
  fixed.is_focused = true;
  reg.Register(fixed);
  EXPECT_EQ(reg.FindById("fixed").view->screen_bounds.height, 4);
  EXPECT_TRUE(reg.FindById("fixed").view->is_focused);
}

// DALi handles are not thread-safe, so readers must run, be copied and be
// destroyed on the UI thread even though the queries come from the worker.
TEST(LiveViewStateTest, ReadersOnlyTouchTheUiThread) {
  FakeUiLoop ui;
  std::mutex mutex;
  std::set<std::thread::id> threads;
  struct Probe {
    std::function<void()> touch;
    Probe(std::function<void()> fn) : touch(std::move(fn)) {}
    Probe(const Probe& other) : touch(other.touch) { touch(); }
    ~Probe() { touch(); }
  };
  const auto touch = [&] {
    std::lock_guard<std::mutex> lock(mutex);
    threads.insert(std::this_thread::get_id());
  };
  AnnotatedViewRegistry reg;
  int width = 10;  // Owned by the UI thread.
  ui.RunSync([&] {
    reg.AttachUiThread(
        [&](std::function<void()> fn) { ui.Post(std::move(fn)); });
    reg.Register(Entry("v"), [probe = Probe(touch), &width] {
      probe.touch();
      return LiveViewState{{0, 0, width, 1}, {}, std::nullopt};
    });
  });
  EXPECT_EQ(reg.FindById("v").view->screen_bounds.width, 10);
  ui.RunSync([&] { width = 20; });
  ASSERT_EQ(reg.GetAnnotatedViews().size(), 1u);
  EXPECT_EQ(reg.GetAnnotatedViews()[0].screen_bounds.width, 20);
  // On the UI thread itself the state is read in place.
  int on_ui = 0;
  ui.RunSync([&] { on_ui = reg.FindById("v").view->screen_bounds.width; });
  EXPECT_EQ(on_ui, 20);
  ui.RunSync([&] {
    reg.Clear();
    reg.DetachUiThread();
  });
  EXPECT_EQ(threads, std::set<std::thread::id>{ui.ThreadId()});
}

TEST(LiveViewStateTest, BusyOrDetachedUiFallsBackToTheLastKnownState) {
  AnnotatedViewRegistry reg;
  std::vector<std::function<void()>> stuck;
  std::mutex mutex;
  int width = 10;
  reg.Register(Entry("v"), [&] {
    return LiveViewState{{0, 0, width, 1}, {}, std::nullopt};
  });
  ASSERT_EQ(reg.FindById("v").view->screen_bounds.width, 10);
  reg.AttachUiThread(
      [&](std::function<void()> fn) {
        std::lock_guard<std::mutex> lock(mutex);
        stuck.push_back(std::move(fn));
      },
      std::chrono::milliseconds(50));
  width = 20;
  // The rebuild must not lose the last known bounds.
  {
    const auto scope = reg.Rebuild();
    reg.Clear();
    reg.Register(Entry("v"), [&] {
      return LiveViewState{{0, 0, width, 1}, {}, std::nullopt};
    });
  }
  const auto query = [&] {
    int seen = -1;
    std::thread worker(
        [&] { seen = reg.FindById("v").view->screen_bounds.width; });
    worker.join();
    return seen;
  };
  EXPECT_EQ(query(), 10);
  EXPECT_FALSE(stuck.empty());

  // Teardown wakes a waiting worker instead of letting it run into the timeout.
  reg.AttachUiThread([](std::function<void()>) {}, std::chrono::seconds(60));
  std::atomic<int> seen{-1};
  std::thread worker(
      [&] { seen = reg.FindById("v").view->screen_bounds.width; });
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  reg.DetachUiThread();
  worker.join();
  EXPECT_EQ(seen.load(), 10);
}

// A trace sink may query the registry (e.g. a focus overlay). The registry
// must not emit traces while holding its mutex, or this self-deadlocks.
TEST(AnnotatedViewRegistryDeathTest, TraceSinkCanReenterRegistry) {
  GTEST_FLAG_SET(death_test_style, "fast");
  EXPECT_EXIT(
      {
        alarm(5);
        AnnotatedViewRegistry reg;
        AnnotatedViewEntry entry;
        entry.id = "btn";
        reg.Register(entry);
        size_t seen = 0;
        SetTraceSink([&](TraceLevel, const std::string&, const std::string&) {
          seen = reg.Size();
        });
        reg.FindById("missing");
        reg.FindById("");
        reg.SetFocused("btn");
        ResetTraceSink();
        std::exit(seen == 1 ? 0 : 3);
      },
      ::testing::ExitedWithCode(0), "");
}

TEST(AnnotatedViewRegistryTest, WorkerSnapshotsStayConsistentUnderUiWrites) {
  AnnotatedViewRegistry reg;
  std::atomic<bool> done{false};
  std::atomic<int> bad_snapshots{0};
  std::thread reader([&] {
    while (!done.load()) {
      int focused = 0;
      for (const auto& v : reg.GetAnnotatedViews()) {
        if (v.id.empty()) ++bad_snapshots;
        if (v.is_focused) ++focused;
      }
      if (focused > 1) ++bad_snapshots;
      reg.FindById("row_7");
      reg.GetFocusedView();
    }
  });
  SetTraceSink([](TraceLevel, const std::string&, const std::string&) {});
  for (int round = 0; round < 300; ++round) {
    for (int i = 0; i < 16; ++i) {
      AnnotatedViewEntry e;
      e.id = "row_" + std::to_string(i);
      e.annotation_role = "listitem";
      e.is_focused = (i == round % 16);
      reg.Register(e);
    }
    reg.SetFocused("row_" + std::to_string((round + 3) % 16));
    if (round % 2 == 0) reg.Clear();
  }
  done.store(true);
  reader.join();
  ResetTraceSink();
  EXPECT_EQ(bad_snapshots.load(), 0);
  EXPECT_EQ(reg.Size(), 16u);
}

TEST(AnnotatedViewRegistryTest, RebuildPublishesWholeListAtomically) {
  AnnotatedViewRegistry reg;
  constexpr size_t kViews = 16;
  const auto rebuild = [&](int round) {
    auto scope = reg.Rebuild();
    reg.Clear();
    for (size_t i = 0; i < kViews; ++i) {
      AnnotatedViewEntry e;
      e.id = "row_" + std::to_string(i);
      e.is_focused = (i == static_cast<size_t>(round) % kViews);
      reg.Register(e);
    }
  };
  rebuild(0);
  ASSERT_EQ(reg.Size(), kViews);

  std::atomic<bool> done{false};
  std::atomic<int> partial{0};
  std::thread worker_reader([&] {
    while (!done.load()) {
      const auto views = reg.GetAnnotatedViews();
      if (views.size() != kViews) ++partial;
      if (!reg.FindById("row_15").success) ++partial;
    }
  });
  SetTraceSink([](TraceLevel, const std::string&, const std::string&) {});
  for (int round = 1; round < 2000; ++round) rebuild(round);
  done.store(true);
  worker_reader.join();
  ResetTraceSink();
  EXPECT_EQ(partial.load(), 0);
  EXPECT_EQ(reg.Size(), kViews);
  EXPECT_EQ(reg.GetFocusedView().view->id, "row_" + std::to_string(1999 % 16));
}

TEST(AnnotatedViewRegistryTest, CanonicalRolesCarryDefaultActionHints) {
  EXPECT_TRUE(IsCanonicalViewRole("searchbox"));
  EXPECT_TRUE(IsCanonicalViewRole("media"));
  EXPECT_FALSE(IsCanonicalViewRole("input"));
  EXPECT_FALSE(IsCanonicalViewRole("gamebar"));
  EXPECT_FALSE(IsCanonicalViewRole(""));
  EXPECT_EQ(DefaultActionHint("searchbox"), "hint=type_query,filters_live");
  EXPECT_EQ(DefaultActionHint("unknown"), "");

  AnnotatedViewRegistry reg;
  AnnotatedViewEntry search;
  search.id = "app.search";
  search.annotation_role = "searchbox";
  ASSERT_TRUE(reg.Register(search));
  EXPECT_EQ(reg.FindById("app.search").view->extra,
            "hint=type_query,filters_live");

  AnnotatedViewEntry custom;
  custom.id = "app.custom";
  custom.annotation_role = "button";
  custom.extra = "action=Browser_OpenPage";
  ASSERT_TRUE(reg.Register(custom));
  EXPECT_EQ(reg.FindById("app.custom").view->extra, "action=Browser_OpenPage");
}

TEST(AnnotatedViewRegistryTest, NotFoundReasonsTellTheAgentWhatToDoNext) {
  SetTraceSink([](TraceLevel, const std::string&, const std::string&) {});
  AnnotatedViewRegistry reg;
  AnnotatedViewEntry e;
  e.id = "a";
  reg.Register(e);
  const auto miss = reg.FindById("b");
  EXPECT_FALSE(miss.success);
  EXPECT_NE(miss.reason.find("View not found: b"), std::string::npos);
  EXPECT_NE(miss.reason.find("1 view(s)"), std::string::npos);
  EXPECT_NE(miss.reason.find("View_GetAnnotatedViews"), std::string::npos);
  EXPECT_NE(reg.GetFocusedView().reason.find("View_GetAnnotatedViews"),
            std::string::npos);
  ResetTraceSink();
}

TEST(AnnotatedViewRegistryTest, RegisterFindFocusUnregister) {
  AnnotatedViewRegistry reg;
  EXPECT_EQ(reg.Size(), 0u);
  EXPECT_FALSE(reg.FindById("").success);
  EXPECT_FALSE(reg.FindById("missing").success);
  EXPECT_FALSE(reg.GetFocusedView().success);

  AnnotatedViewEntry empty;
  EXPECT_FALSE(reg.Register(empty));

  AnnotatedViewEntry a;
  a.id = "btn_scan";
  a.type = "Button";
  a.description = "Scan Bluetooth devices";
  a.annotation_name = "Scan";
  a.annotation_role = "button";
  a.window_bounds = {10, 20, 120, 48};
  a.is_focused = true;
  EXPECT_TRUE(reg.Register(a));

  AnnotatedViewEntry b;
  b.id = "sw_bt";
  b.type = "Switch";
  b.description = "Bluetooth toggle";
  b.is_focused = true;
  EXPECT_TRUE(reg.Register(b));

  // Registering b as focused clears focus on a.
  EXPECT_EQ(reg.Size(), 2u);
  const auto focused = reg.GetFocusedView();
  ASSERT_TRUE(focused.success);
  EXPECT_EQ(focused.view->id, "sw_bt");

  const auto found = reg.FindById("btn_scan");
  ASSERT_TRUE(found.success);
  EXPECT_FALSE(found.view->is_focused);
  EXPECT_EQ(found.view->annotation_name, "Scan");

  EXPECT_FALSE(reg.SetFocused("does_not_exist"));
  EXPECT_TRUE(reg.SetFocused("btn_scan"));
  EXPECT_EQ(reg.GetFocusedView().view->id, "btn_scan");

  EXPECT_TRUE(reg.SetFocused(""));
  EXPECT_FALSE(reg.GetFocusedView().success);

  EXPECT_FALSE(reg.Unregister("missing"));
  EXPECT_TRUE(reg.Unregister("sw_bt"));
  EXPECT_EQ(reg.Size(), 1u);
}

TEST(StateStoreTest, WalPersistenceAndRollback) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_state_store_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  {
    StateStore store;
    ASSERT_TRUE(store.Open(db));
    EXPECT_EQ(store.Generation(), 0u);
    EXPECT_TRUE(store.SetValue("bt.enabled", "true"));
    EXPECT_EQ(store.Generation(), 1u);
    EXPECT_EQ(store.GetValue("bt.enabled"), "true");
    EXPECT_FALSE(store.GetValue("missing").has_value());

    // Negative: failed transaction must roll back all mutations & generation.
    const bool tx_ok = store.RunInTransaction([](StateStore& s) {
      EXPECT_TRUE(
          s.Exec("INSERT INTO kv_store(key, value) VALUES ('temp', '1');"));
      return false;
    });
    EXPECT_FALSE(tx_ok);
    EXPECT_FALSE(store.GetValue("temp").has_value());
    EXPECT_EQ(store.Generation(), 1u);

    // Negative: empty key rejected.
    EXPECT_FALSE(store.SetValue("", "val"));
    store.Close();
  }

  // Reopen confirms persistence.
  StateStore reopened;
  ASSERT_TRUE(reopened.Open(db));
  EXPECT_EQ(reopened.GetValue("bt.enabled"), "true");
  EXPECT_EQ(reopened.Generation(), 1u);
  EXPECT_TRUE(reopened.DeleteValue("bt.enabled"));
  EXPECT_FALSE(reopened.GetValue("bt.enabled").has_value());

  std::filesystem::remove_all(dir);
}

TEST(StateStoreTest, NonStandardExceptionRollsBackAndRestoresDepth) {
  StateStore store;
  ASSERT_TRUE(store.Open(":memory:"));
  bool ok = true;
  EXPECT_NO_THROW(ok = store.RunInTransaction([](StateStore& s) -> bool {
    s.Exec("INSERT INTO kv_store(key, value) VALUES ('temp', '1');");
    throw 42;
  }));
  EXPECT_FALSE(ok);
  EXPECT_FALSE(store.LastError().empty());
  EXPECT_FALSE(store.GetValue("temp").has_value());

  // Nested: only the inner savepoint is undone.
  EXPECT_NO_THROW(ok = store.RunInTransaction([](StateStore& s) {
    s.Exec("INSERT INTO kv_store(key, value) VALUES ('outer', '1');");
    EXPECT_FALSE(s.RunInTransaction([](StateStore& n) -> bool {
      n.Exec("INSERT INTO kv_store(key, value) VALUES ('inner', '1');");
      throw 7;
    }));
    return true;
  }));
  EXPECT_TRUE(ok);
  EXPECT_EQ(store.GetValue("outer"), "1");
  EXPECT_FALSE(store.GetValue("inner").has_value());

  // The next transaction is top-level again: it commits a generation.
  const uint64_t before = store.Generation();
  EXPECT_TRUE(store.SetValue("k", "v"));
  EXPECT_EQ(store.Generation(), before + 1);
}

TEST(StateStoreTest, ReadsTellMissingFromFailed) {
  using Status = StateStore::ReadStatus;
  StateStore store;
  std::string value = "kept";
  uint64_t generation = 77;
  EXPECT_EQ(store.ReadValue("k", &value), Status::kError);
  EXPECT_EQ(store.ReadGeneration(&generation), Status::kError);
  EXPECT_FALSE(store.LastError().empty());

  ASSERT_TRUE(store.Open(":memory:"));
  EXPECT_EQ(store.ReadValue("k", &value), Status::kNotFound);
  EXPECT_EQ(value, "kept");
  ASSERT_TRUE(store.SetValue("k", "v"));
  EXPECT_EQ(store.ReadValue("k", &value), Status::kOk);
  EXPECT_EQ(value, "v");
  EXPECT_EQ(store.ReadGeneration(&generation), Status::kOk);
  EXPECT_EQ(generation, 1u);

  ASSERT_TRUE(store.Exec("DROP TABLE kv_store; DROP TABLE schema_meta;"));
  EXPECT_EQ(store.ReadValue("k", &value), Status::kError);
  EXPECT_EQ(store.ReadGeneration(&generation), Status::kError);
  EXPECT_EQ(generation, 1u);
  EXPECT_NE(store.LastError().find("no such table"), std::string::npos);
}

TEST(StateStoreTest, KeyThatCannotBeBoundIsAFailedRead) {
  using Status = StateStore::ReadStatus;
  StateStore store;
  ASSERT_TRUE(store.Open(":memory:"));
  ASSERT_TRUE(store.SetValue("k", "v"));
  sqlite3_limit(store.Handle(), SQLITE_LIMIT_LENGTH, 64);

  std::string value = "kept";
  EXPECT_EQ(store.ReadValue(std::string(65, 'x'), &value), Status::kError);
  EXPECT_EQ(value, "kept");
  EXPECT_NE(store.LastError().find("too big"), std::string::npos)
      << store.LastError();
  // The connection stays usable.
  EXPECT_EQ(store.ReadValue(std::string(64, 'x'), &value), Status::kNotFound);
  EXPECT_EQ(store.ReadValue("k", &value), Status::kOk);
  EXPECT_EQ(value, "v");
}

TEST(StateStoreTest, WriteOrDeleteThatCannotBeBoundFailsAndPreservesState) {
  StateStore store;
  ASSERT_TRUE(store.Open(":memory:"));
  const std::string long_key(65, 'x');
  ASSERT_TRUE(store.SetValue("k", "v"));
  ASSERT_TRUE(store.SetValue(long_key, "keep"));
  const uint64_t gen_before = store.Generation();

  const int prev_limit = sqlite3_limit(store.Handle(), SQLITE_LIMIT_LENGTH, 64);

  // SetValue with unbindable key must fail and roll back without inserting
  // NULL.
  EXPECT_FALSE(store.SetValue(long_key, "new"));
  EXPECT_NE(store.LastError().find("too big"), std::string::npos)
      << store.LastError();
  EXPECT_EQ(store.Generation(), gen_before);

  // SetValue with unbindable value must fail and preserve the existing row.
  EXPECT_FALSE(store.SetValue("k", std::string(65, 'v')));
  EXPECT_NE(store.LastError().find("too big"), std::string::npos)
      << store.LastError();
  EXPECT_EQ(store.Generation(), gen_before);

  // DeleteValue with unbindable key must fail and preserve the existing row.
  EXPECT_FALSE(store.DeleteValue(long_key));
  EXPECT_NE(store.LastError().find("too big"), std::string::npos)
      << store.LastError();
  EXPECT_EQ(store.Generation(), gen_before);

  sqlite3_limit(store.Handle(), SQLITE_LIMIT_LENGTH, prev_limit);

  // Existing rows are preserved and no NULL-key row was inserted.
  EXPECT_EQ(store.GetValue("k"), "v");
  EXPECT_EQ(store.GetValue(long_key), "keep");
  sqlite3_stmt* stmt = nullptr;
  ASSERT_EQ(
      sqlite3_prepare_v2(store.Handle(),
                         "SELECT COUNT(*) FROM kv_store WHERE key IS NULL;", -1,
                         &stmt, nullptr),
      SQLITE_OK);
  const int step_rc = sqlite3_step(stmt);
  const int null_rows =
      step_rc == SQLITE_ROW ? sqlite3_column_int(stmt, 0) : -1;
  sqlite3_finalize(stmt);
  ASSERT_EQ(step_rc, SQLITE_ROW);
  EXPECT_EQ(null_rows, 0);

  // Connection remains usable and normal set/delete (including missing key)
  // work.
  EXPECT_TRUE(store.SetValue("k2", "v2"));
  EXPECT_EQ(store.GetValue("k2"), "v2");
  EXPECT_TRUE(store.DeleteValue("missing"));
}

TEST(ExternalChangeDetectorTest, IgnoresOwnCommitsAndSeesOthers) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_change_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();
  StateStore own;
  StateStore other;
  ASSERT_TRUE(own.Open(db));
  ASSERT_TRUE(other.Open(db));
  ExternalChangeDetector detector(own);
  detector.Reset();
  EXPECT_FALSE(detector.Poll());

  ASSERT_TRUE(own.SetValue("k", "own"));
  ASSERT_TRUE(own.BumpGeneration());
  EXPECT_FALSE(detector.Poll());
  // Rolled-back bumps were never committed and must not hide a real change.
  EXPECT_FALSE(own.RunInTransaction([](StateStore& s) {
    s.BumpGeneration();
    return false;
  }));
  ASSERT_TRUE(own.RunInTransaction([](StateStore& s) {
    s.RunInTransaction([](StateStore& n) {
      n.BumpGeneration();
      return false;
    });
    return true;
  }));
  EXPECT_FALSE(detector.Poll());

  ASSERT_TRUE(other.SetValue("k", "other"));
  EXPECT_TRUE(detector.Poll());
  EXPECT_FALSE(detector.Poll());

  ASSERT_TRUE(own.SetValue("k", "own"));
  ASSERT_TRUE(other.SetValue("k", "other"));
  EXPECT_TRUE(detector.Poll());

  // An unreadable store is an error, not a change.
  ASSERT_TRUE(own.Exec("DROP TABLE schema_meta;"));
  EXPECT_FALSE(detector.Poll());
  other.Close();
  own.Close();
  std::filesystem::remove_all(dir);
}

std::set<int> InheritableFds() {
  std::set<int> fds;
  for (int fd = 0; fd < 256; ++fd) {
    const int flags = fcntl(fd, F_GETFD);
    if (flags >= 0 && !(flags & FD_CLOEXEC)) fds.insert(fd);
  }
  return fds;
}

TEST(StateWatcherTest, DescriptorsAreNotInheritedByChildProcesses) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_watch_fd_test";
  const auto before = InheritableFds();
  StateWatcher watcher;
  ASSERT_TRUE(watcher.Start((dir / "state.db").string(), [] {}));
  EXPECT_EQ(InheritableFds(), before);
  watcher.Stop();
  std::filesystem::remove_all(dir);
}

TEST(StateWatcherDeathTest, PollFailureStopsTheWatcherAndIsTraced) {
  GTEST_FLAG_SET(death_test_style, "fast");
  EXPECT_EXIT(
      {
        alarm(5);
        const auto dir = std::filesystem::temp_directory_path() /
                         "dali_action_watch_poll_test";
        std::atomic<bool> traced{false};
        SetTraceSink(
            [&](TraceLevel level, const std::string&, const std::string& line) {
              if (level == TraceLevel::kError &&
                  line.find("evt=state_watch_err") != std::string::npos) {
                traced = true;
              }
            });
        {
          StateWatcher watcher;
          poll_fails = true;
          if (!watcher.Start((dir / "state.db").string(), [] {})) std::exit(2);
          const bool stopped =
              WaitUntil([&] { return !watcher.IsRunning(); }, 1000);
          if (!stopped || !traced) std::_Exit(3);
          // The failed watcher can be restarted and destroyed.
          poll_fails = false;
          if (!watcher.Start((dir / "state.db").string(), [] {})) std::exit(4);
          if (!watcher.IsRunning()) std::exit(5);
        }
        ResetTraceSink();
        std::filesystem::remove_all(dir);
        std::exit(0);
      },
      ::testing::ExitedWithCode(0), "");
}

TEST(StateWatcherTest, DetectsExternalWrite) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_state_watch_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  StateStore writer;
  ASSERT_TRUE(writer.Open(db));

  std::atomic<int> events{0};
  StateWatcher watcher;
  ASSERT_TRUE(watcher.Start(db, [&]() { events.fetch_add(1); }));

  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  ASSERT_TRUE(writer.SetValue("sync.key", "42"));

  for (int i = 0; i < 40 && events.load() == 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  watcher.Stop();
  EXPECT_GT(events.load(), 0);
  std::filesystem::remove_all(dir);
}

// SQLite writes the WAL, which wakes the watcher, before it publishes the
// commit to other connections. A reader that is fast enough sees the old state
// and needs another event once the commit is visible.
TEST(StateWatcherTest, NotifiesAfterACommitIsVisible) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_state_visible_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();
  StateStore writer;
  ASSERT_TRUE(writer.Open(db));

  struct Probe {
    std::atomic<int> events{0};
    int before_visible = 0;
  } probe;
  StateWatcher watcher;
  ASSERT_TRUE(watcher.Start(db, [&] { probe.events.fetch_add(1); }));

  // Runs between the WAL write and the end of COMMIT: wait until the watcher
  // has handled every event of the write itself.
  sqlite3_wal_hook(
      writer.Handle(),
      [](void* data, sqlite3*, const char*, int) {
        auto* p = static_cast<Probe*>(data);
        WaitUntil([&] { return p->events.load() > 0; }, 1000);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        p->before_visible = p->events.load();
        return SQLITE_OK;
      },
      &probe);
  const auto notified = [&] {
    return WaitUntil([&] { return probe.events.load() > probe.before_visible; },
                     1000);
  };

  ASSERT_TRUE(writer.SetValue("k", "v"));
  EXPECT_GT(probe.before_visible, 0);
  EXPECT_TRUE(notified()) << "after a transaction";

  ASSERT_TRUE(writer.BumpGeneration());
  EXPECT_TRUE(notified()) << "after an auto-committed bump";

  watcher.Stop();
  writer.Close();
  std::filesystem::remove_all(dir);
}

TEST(TraceLogTest, FormatsSanitizesAndCapturesEvents) {
  struct Captured {
    TraceLevel level;
    std::string tag;
    std::string line;
  };
  std::vector<Captured> captured;
  SetTraceAppId("org.tizen.testapp");
  SetTraceSink(
      [&](TraceLevel level, const std::string& tag, const std::string& line) {
        captured.push_back({level, tag, line});
      });

  EXPECT_EQ(SanitizeTraceValue("hello world\nnext"), "hello_world_next");
  EXPECT_EQ(SanitizeTraceValue(""), "-");
  EXPECT_EQ(FormatTraceLine("ui_click", "org.tizen.settings", "Scan Now", "ok",
                            "k=v 1"),
            "evt=ui_click app=org.tizen.settings target=Scan_Now status=ok "
            "detail=k=v_1");

  TraceUiClick("Scan");
  TraceUiSwitch("bt.buds", true);
  TraceUiCheckbox("rem.1", false);
  TraceUiTab("home.tab.live");
  TraceUiNav("settings.nav.bluetooth");
  TraceWarnErr("action_err", "View_FindById", "not_found=missing");
  TraceErr("state_write_err", "k", "db_closed");

  ASSERT_EQ(captured.size(), 7u);
  EXPECT_EQ(captured[0].tag, kTraceLogTag);
  EXPECT_EQ(captured[0].level, TraceLevel::kInfo);
  EXPECT_NE(captured[0].line.find("evt=ui_click"), std::string::npos);
  EXPECT_NE(captured[1].line.find("evt=ui_switch_toggled"), std::string::npos);
  EXPECT_NE(captured[1].line.find("selected=true"), std::string::npos);
  EXPECT_NE(captured[2].line.find("evt=ui_checkbox_toggled"),
            std::string::npos);
  EXPECT_NE(captured[2].line.find("checked=false"), std::string::npos);
  EXPECT_NE(captured[3].line.find("evt=ui_tab_selected"), std::string::npos);
  EXPECT_NE(captured[4].line.find("evt=ui_nav_selected"), std::string::npos);
  EXPECT_EQ(captured[5].level, TraceLevel::kWarn);
  EXPECT_NE(captured[5].line.find("evt=action_err"), std::string::npos);
  EXPECT_EQ(captured[6].level, TraceLevel::kError);
  EXPECT_NE(captured[6].line.find("evt=state_write_err"), std::string::npos);

  // Verify StateStore and AnnotatedViewRegistry emit structured events.
  captured.clear();
  AnnotatedViewRegistry reg;
  EXPECT_FALSE(reg.FindById("missing").success);
  ASSERT_EQ(captured.size(), 1u);
  EXPECT_NE(captured[0].line.find("evt=action_err"), std::string::npos);

  captured.clear();
  StateStore store;
  EXPECT_FALSE(store.SetValue("k", "v"));  // db closed -> state_write_err
  ASSERT_EQ(captured.size(), 1u);
  EXPECT_NE(captured[0].line.find("evt=state_write_err"), std::string::npos);

  ASSERT_TRUE(store.Open(":memory:"));
  EXPECT_TRUE(store.SetValue("k", "v"));
  ASSERT_EQ(captured.size(), 2u);
  EXPECT_NE(captured[1].line.find("evt=state_write_ok"), std::string::npos);

  ResetTraceSink();
}

// Domain models commit through RunInTransaction with raw SQL. Each top-level
// commit must emit exactly one state_write_ok so DALI_TRACE consumers see
// the write; rollbacks and nested savepoints must not add events.
TEST(DaliTraceTest, DomainTransactionCommitEmitsOneWriteEvent) {
  std::vector<std::string> lines;
  SetTraceSink([&](TraceLevel, const std::string&, const std::string& line) {
    lines.push_back(line);
  });
  StateStore store;
  ASSERT_TRUE(store.Open(":memory:"));
  ASSERT_TRUE(store.Exec("CREATE TABLE t(v INTEGER);"));
  auto count = [&](const char* evt) {
    size_t n = 0;
    for (const auto& l : lines) n += l.find(evt) != std::string::npos;
    return n;
  };

  lines.clear();
  ASSERT_TRUE(store.RunInTransaction([](StateStore& s) {
    return s.Exec("INSERT INTO t VALUES (1);") &&
           s.RunInTransaction([](StateStore& n) {
             return n.Exec("INSERT INTO t VALUES (2);");
           });
  }));
  EXPECT_EQ(count("evt=state_write_ok"), 1u);
  EXPECT_EQ(count("target=tx"), 1u);

  lines.clear();
  EXPECT_FALSE(store.RunInTransaction([](StateStore& s) {
    s.Exec("INSERT INTO t VALUES (3);");
    return false;
  }));
  EXPECT_EQ(count("evt=state_write_ok"), 0u);

  lines.clear();
  ASSERT_TRUE(store.SetValue("k", "v"));
  EXPECT_EQ(count("evt=state_write_ok"), 1u);
  EXPECT_EQ(count("target=k"), 1u);
  ResetTraceSink();
}

TEST(StateDbPathTest, IsInTheDataDirectory) {
  EXPECT_EQ(SharedStateDbPath("/data/app/"), "/data/app/state.db");
  EXPECT_EQ(SharedStateDbPath("/data/app"), "/data/app/state.db");
  EXPECT_EQ(SharedStateDbPath("/data/app", "other.db"), "/data/app/other.db");
}

TEST(StateDbPathTest, UnknownDataDirectoryIsNotGuessed) {
  const std::string path = SharedStateDbPath("");
  EXPECT_EQ(path, "");
  StateStore store;
  EXPECT_FALSE(store.Open(path));
  EXPECT_FALSE(store.LastError().empty());
}

}  // namespace
}  // namespace action_common
