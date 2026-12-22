#include <dlfcn.h>
#include <glib.h>
#include <gtest/gtest.h>
#include <linux/futex.h>
#include <malloc.h>
#include <sys/syscall.h>
#include <tizen_core.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "action_common/state_store.h"
#include "action_common/tidl_worker_host.h"
#include "action_common/tizen_core_worker.h"
#include "action_common/trace_log.h"
#include "tizen_core_worker_test_hooks.h"

namespace {

// Fault injection: this executable's definitions take precedence over
// libtizen-core for the statically linked worker under test.
std::function<bool()> add_idle_fails;  // Called on the enqueueing thread.
std::atomic<int> destroyed_tasks{0};
// Progress of the worker, reported by its test hooks.
std::atomic<bool> sync_job_queued{false};
std::atomic<bool> sync_job_dropped{false};
std::atomic<bool> deferred_stop_done{false};
// Keeps InvokeSync() from handling the loss of its job.
std::atomic<bool> hold_dropped_sync_job{false};

template <typename Fn>
Fn* RealSymbol(const char* name) {
  return reinterpret_cast<Fn*>(dlsym(RTLD_NEXT, name));
}

}  // namespace

extern "C" int tizen_core_add_idle_job(tizen_core_h core,
                                       tizen_core_task_cb callback,
                                       void* user_data,
                                       tizen_core_source_h* source) {
  if (add_idle_fails && add_idle_fails()) return TIZEN_CORE_ERROR_OUT_OF_MEMORY;
  static auto* real =
      RealSymbol<decltype(tizen_core_add_idle_job)>("tizen_core_add_idle_job");
  return real(core, callback, user_data, source);
}

extern "C" int tizen_core_task_destroy(tizen_core_task_h task) {
  static auto* real =
      RealSymbol<decltype(tizen_core_task_destroy)>("tizen_core_task_destroy");
  const int ret = real(task);
  ++destroyed_tasks;
  return ret;
}

namespace action_common::test_hooks {

void OnSyncJobQueued() { sync_job_queued = true; }

void OnSyncJobDropped() {
  sync_job_dropped = true;
  while (hold_dropped_sync_job) {
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
}

void OnDeferredStopDone() { deferred_stop_done = true; }

}  // namespace action_common::test_hooks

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

// Bounds a death test child: alarm() does not end it, because tizen-core may
// leave SIGALRM blocked.
void ExitAfter(std::chrono::seconds limit) {
  std::thread([limit] {
    std::this_thread::sleep_for(limit);
    std::_Exit(9);
  }).detach();
}

// Fails the given number of tizen_core_add_idle_job() calls. The first one is
// held inside the call until Release().
class IdleFault {
 public:
  explicit IdleFault(int failures) : remaining_(failures) {
    add_idle_fails = [this] {
      if (remaining_.fetch_sub(1) <= 0) return false;
      entered_ = true;
      WaitUntil([this] { return released_.load(); });
      return true;
    };
  }
  ~IdleFault() { add_idle_fails = nullptr; }
  bool Entered() const { return entered_; }
  void Release() { released_ = true; }

 private:
  std::atomic<int> remaining_;
  std::atomic<bool> entered_{false};
  std::atomic<bool> released_{false};
};

TEST(TizenCoreWorkerFaultTest, EveryAcceptedJobRunsExactlyOnce) {
  TizenCoreWorker worker("tidl-fault");
  ASSERT_TRUE(worker.Start());
  constexpr int kPosts = 3;
  std::atomic<int> runs[kPosts] = {};
  std::atomic<bool> accepted[kPosts] = {};
  std::atomic<int> sync_runs{0};
  std::atomic<bool> sync_ok{false};
  const auto post = [&](int i) {
    accepted[i] = worker.Post([&runs, i] { ++runs[i]; });
  };
  {
    IdleFault fault(2);
    std::atomic<bool> first_done{false};
    std::thread first([&] {
      post(0);
      first_done = true;
    });
    // The others arrive while the first one is still being scheduled.
    ASSERT_TRUE(WaitUntil([&] { return fault.Entered() || first_done; }));
    post(1);
    std::thread waiter(
        [&] { sync_ok = worker.InvokeSync([&sync_runs] { ++sync_runs; }); });
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
    fault.Release();
    first.join();
    waiter.join();
    post(2);
    EXPECT_TRUE(accepted[1]);
    // No later Post() or Stop() is needed to get them going.
    WaitUntil([&] { return runs[1] == 1 && runs[2] == 1; }, 1000);
    for (int i = 0; i < kPosts; ++i) {
      EXPECT_EQ(runs[i], accepted[i] ? 1 : 0) << "job " << i;
    }
  }
  worker.Stop();
  for (int i = 0; i < kPosts; ++i) {
    EXPECT_EQ(runs[i], accepted[i] ? 1 : 0) << "job " << i;
  }
  EXPECT_TRUE(sync_ok);
  EXPECT_EQ(sync_runs, 1);
}

// The child of a "fast" death test is a fork of this process, in which other
// tests may have run before, for example with --gtest_repeat.
class WorkerDeathTest : public ::testing::Test {
 protected:
  void SetUp() override {
    // A task thread may outlive tizen_core_task_destroy() for a moment. A fork
    // at that time could copy a lock that nobody releases in the child.
    ASSERT_TRUE(WaitUntil([] {
      const std::filesystem::directory_iterator threads("/proc/self/task");
      return std::distance(begin(threads), end(threads)) == 1;
    }));
    // The other tests run the hooks too.
    sync_job_queued = false;
    sync_job_dropped = false;
    deferred_stop_done = false;
    hold_dropped_sync_job = false;
    destroyed_tasks = 0;
  }
};

using TizenCoreWorkerFaultDeathTest = WorkerDeathTest;
using TidlWorkerHostDeathTest = WorkerDeathTest;

TEST_F(TizenCoreWorkerFaultDeathTest, CaptureOfAPostMayStopTheWorker) {
  GTEST_FLAG_SET(death_test_style, "fast");
  EXPECT_EXIT(
      {
        ExitAfter(std::chrono::seconds(5));
        TizenCoreWorker worker("tidl-fault-stop");
        const auto post_stopper = [&worker] {
          return worker.Post(
              [stopper = std::shared_ptr<void>(
                   nullptr, [&worker](void*) { worker.Stop(); })] {});
        };
        if (!worker.Start()) std::exit(2);
        {
          IdleFault fault(1);
          fault.Release();
          post_stopper();
        }
        worker.Stop();
        if (worker.IsRunning()) std::exit(3);
        // Rejected: the capture is released on this thread.
        if (post_stopper()) std::exit(4);
        std::exit(0);
      },
      ::testing::ExitedWithCode(0), "");
}

TEST(TizenCoreWorkerFaultTest, FailedStartCanBeRepeated) {
  TizenCoreWorker worker("tidl-fault-start");
  {
    IdleFault fault(1);
    fault.Release();
    EXPECT_FALSE(worker.Start());
  }
  EXPECT_FALSE(worker.IsRunning());
  EXPECT_FALSE(worker.Post([] {}));
  ASSERT_TRUE(worker.Start());
  EXPECT_TRUE(worker.InvokeSync([] {}));
  worker.Stop();
}

// The caller of a dropped job handles the loss only after the helper thread has
// released the worker, and must not touch what is gone by then.
TEST_F(TizenCoreWorkerFaultDeathTest, DroppedSyncCallerOutlivesTheWorker) {
  GTEST_FLAG_SET(death_test_style, "fast");
  EXPECT_EXIT(
      {
        ExitAfter(std::chrono::seconds(10));
        mallopt(M_PERTURB, 0x5a);  // Makes a use of freed memory visible.
        const std::string name = "tidl-destroyed-while-a-caller-waits";
        std::atomic<bool> traced{false};
        SetTraceSink(
            [&](TraceLevel, const std::string&, const std::string& line) {
              if (line.find("sync_job_dropped") != std::string::npos &&
                  line.find(name) != std::string::npos) {
                traced = true;
              }
            });
        auto worker = std::make_unique<TizenCoreWorker>(name);
        if (!worker->Start()) std::_Exit(2);
        hold_dropped_sync_job = true;
        std::atomic<bool> gate{false};
        worker->Post([&] {
          WaitUntil([&] { return gate.load(); });
          worker.reset();
        });
        bool ok = true;
        std::thread waiting(
            [&, target = worker.get()] { ok = target->InvokeSync([] {}); });
        if (!WaitUntil([] { return sync_job_queued.load(); })) std::_Exit(3);
        gate = true;
        if (!WaitUntil([] { return sync_job_dropped && deferred_stop_done; })) {
          std::_Exit(4);
        }
        hold_dropped_sync_job = false;
        waiting.join();
        std::_Exit(ok ? 5 : traced ? 0 : 6);
      },
      ::testing::ExitedWithCode(0), "");
}

TEST_F(TizenCoreWorkerFaultDeathTest, DestructionOnWorkerThreadReleasesTask) {
  GTEST_FLAG_SET(death_test_style, "fast");
  EXPECT_EXIT(
      {
        ExitAfter(std::chrono::seconds(10));
        auto worker = std::make_unique<TizenCoreWorker>("tidl-self-destroy");
        if (!worker->Start()) std::exit(2);
        destroyed_tasks = 0;
        std::atomic<bool> gate{false};
        std::atomic<bool> pending_ran{false};
        worker->Post([&] {
          WaitUntil([&] { return gate.load(); });
          worker.reset();
        });
        worker->Post([&] { pending_ran = true; });
        gate = true;
        if (!WaitUntil([] { return destroyed_tasks.load() == 1; })) {
          std::_Exit(4);
        }
        std::_Exit(pending_ran ? 5 : 0);
      },
      ::testing::ExitedWithCode(0), "");
}

std::string FreshDbPath(const std::string& name) {
  const auto dir = std::filesystem::temp_directory_path() / name;
  std::filesystem::remove_all(dir);
  return (dir / "state.db").string();
}

TEST(TizenCoreWorkerTest, RunsJobsOffTheCallingThread) {
  TizenCoreWorker worker("tidl-test");
  ASSERT_TRUE(worker.Start());
  EXPECT_TRUE(worker.IsRunning());
  EXPECT_FALSE(worker.IsCurrentThread());

  std::thread::id job_thread;
  bool on_worker = false;
  GMainContext* job_context = nullptr;
  ASSERT_TRUE(worker.InvokeSync([&] {
    job_thread = std::this_thread::get_id();
    on_worker = worker.IsCurrentThread();
    job_context = g_main_context_get_thread_default();
  }));

  EXPECT_NE(job_thread, std::this_thread::get_id());
  EXPECT_EQ(job_thread, worker.ThreadId());
  EXPECT_TRUE(on_worker);
  // rpc-port binds stub sources to this context at Listen() time.
  EXPECT_NE(job_context, nullptr);
  EXPECT_NE(job_context, g_main_context_default());

  worker.Stop();
  EXPECT_FALSE(worker.IsRunning());
}

TEST(TizenCoreWorkerTest, StopRunsQueuedJobsInFifoOrder) {
  TizenCoreWorker worker("tidl-fifo");
  ASSERT_TRUE(worker.Start());
  std::vector<int> order;
  for (int i = 0; i < 200; ++i) {
    ASSERT_TRUE(worker.Post([&order, i] { order.push_back(i); }));
  }
  worker.Stop();
  ASSERT_EQ(order.size(), 200u);
  for (int i = 0; i < 200; ++i) {
    EXPECT_EQ(order[static_cast<size_t>(i)], i);
  }
}

TEST(TizenCoreWorkerTest, RejectsJobsOutsideRunningWindow) {
  TizenCoreWorker worker("tidl-reject");
  bool ran = false;
  EXPECT_FALSE(worker.Post([&] { ran = true; }));
  EXPECT_FALSE(worker.InvokeSync([&] { ran = true; }));
  worker.Stop();  // Stop before Start is a no-op.

  ASSERT_TRUE(worker.Start());
  worker.Stop();
  worker.Stop();  // Repeated Stop is a no-op.
  EXPECT_FALSE(worker.Post([&] { ran = true; }));
  EXPECT_FALSE(worker.InvokeSync([&] { ran = true; }));
  EXPECT_FALSE(ran);

  // A stopped worker can be restarted on a new task thread.
  ASSERT_TRUE(worker.Start());
  EXPECT_TRUE(worker.InvokeSync([&] { ran = true; }));
  EXPECT_TRUE(ran);
  worker.Stop();
}

TEST(TizenCoreWorkerTest, NestedInvokeAndStopOnWorkerDoNotDeadlock) {
  TizenCoreWorker worker("tidl-nested");
  ASSERT_TRUE(worker.Start());
  int depth = 0;
  ASSERT_TRUE(worker.InvokeSync([&] {
    ++depth;
    EXPECT_TRUE(worker.InvokeSync([&] { ++depth; }));
    worker.Stop();  // Refused on the worker thread; must not self-join.
  }));
  EXPECT_EQ(depth, 2);
  EXPECT_TRUE(worker.IsRunning());
  worker.Stop();
}

TEST(TizenCoreWorkerTest, ThrowingJobIsContained) {
  TizenCoreWorker worker("tidl-throw");
  ASSERT_TRUE(worker.Start());
  EXPECT_FALSE(worker.InvokeSync([] { throw std::runtime_error("boom"); }));
  EXPECT_TRUE(worker.Post([] { throw 42; }));
  bool still_alive = false;
  EXPECT_TRUE(worker.InvokeSync([&] { still_alive = true; }));
  EXPECT_TRUE(still_alive);
  worker.Stop();
}

TEST(TizenCoreWorkerTest, ConcurrentPostersAreSerializedOnWorker) {
  TizenCoreWorker worker("tidl-mpsc");
  ASSERT_TRUE(worker.Start());
  int counter = 0;  // Only touched on the worker thread.
  std::vector<std::thread> posters;
  for (int t = 0; t < 4; ++t) {
    posters.emplace_back([&] {
      for (int i = 0; i < 250; ++i) {
        worker.Post([&counter] { ++counter; });
      }
    });
  }
  for (auto& th : posters) {
    th.join();
  }
  worker.Stop();
  EXPECT_EQ(counter, 1000);
}

TEST(TizenCoreWorkerTest,
     RejectsJobsWhenQueueIsFullWithoutDeadlockingTraceOrStop) {
  TizenCoreWorker worker("tidl-bounded", /*max_queue_size=*/2);
  std::atomic<bool> saw_queue_full{false};
  std::atomic<bool> trace_reentered{false};
  SetTraceSink(
      [&](TraceLevel level, const std::string&, const std::string& line) {
        if (level == TraceLevel::kError &&
            line.find("queue_full=2") != std::string::npos) {
          saw_queue_full = true;
          // Re-entering worker from trace sink must not self-deadlock.
          trace_reentered = worker.IsRunning();
        }
      });

  ASSERT_TRUE(worker.Start());
  std::atomic<bool> in_gate{false};
  ASSERT_TRUE(worker.Post([&] {
    in_gate = true;
    // Stay blocked until Stop() flips accepting_ to false so the queue is still
    // full when Stop() enqueues last_job.
    WaitUntil([&] { return !worker.IsRunning(); });
  }));
  ASSERT_TRUE(WaitUntil([&] { return in_gate.load(); }));

  // Fill the bounded queue (capacity 2) while worker is busy in the gate job.
  std::atomic<int> accepted_ran{0};
  ASSERT_TRUE(worker.Post([&] { ++accepted_ran; }));
  ASSERT_TRUE(worker.Post([&] { ++accepted_ran; }));

  // 3rd queued job must be rejected, and its sole capture destroyed outside the
  // lock (no temporary DropProbe before Post).
  std::atomic<bool> rejected_ran{false};
  std::atomic<bool> dtor_reentered{false};
  struct DropProbe {
    TizenCoreWorker* w;
    std::atomic<bool>* reentered;
    DropProbe(TizenCoreWorker* worker_ptr, std::atomic<bool>* flag)
        : w(worker_ptr), reentered(flag) {}
    ~DropProbe() { *reentered = w->IsRunning(); }
  };
  auto probe = std::make_shared<DropProbe>(&worker, &dtor_reentered);
  const bool accepted_third =
      worker.Post([p = std::move(probe), &rejected_ran] {
        (void)p;
        rejected_ran = true;
      });

  EXPECT_FALSE(accepted_third);
  EXPECT_TRUE(saw_queue_full.load());
  EXPECT_TRUE(trace_reentered.load());
  EXPECT_TRUE(dtor_reentered.load());

  // Stop() must still enqueue and run last_job even when the queue is full.
  bool last_ran = false;
  worker.Stop([&] { last_ran = true; });
  ResetTraceSink();

  EXPECT_EQ(accepted_ran.load(), 2);
  EXPECT_FALSE(rejected_ran.load());
  EXPECT_TRUE(last_ran);
}

class ReleaseProbe {
 public:
  ReleaseProbe(std::thread::id* released_on, std::vector<int>* release_order,
               int id)
      : released_on_(released_on), release_order_(release_order), id_(id) {}
  ReleaseProbe(const ReleaseProbe&) = delete;
  ReleaseProbe& operator=(const ReleaseProbe&) = delete;
  ~ReleaseProbe() {
    *released_on_ = std::this_thread::get_id();
    release_order_->push_back(id_);
  }

 private:
  std::thread::id* released_on_;
  std::vector<int>* release_order_;
  int id_;
};

TEST(TidlWorkerHostTest, InstallsAndReleasesBindingsOnWorker) {
  const std::string db = FreshDbPath("dali_tidl_host_test");
  TidlWorkerHost host("tidl-host");
  EXPECT_FALSE(
      host.Install([](StateStore&) { return std::make_shared<int>(); }));
  ASSERT_TRUE(host.Start(db));

  std::thread::id installed_on;
  std::thread::id released_on;
  std::vector<int> release_order;
  for (int id = 1; id <= 3; ++id) {
    ASSERT_TRUE(host.Install([&, id](StateStore& store) {
      installed_on = std::this_thread::get_id();
      EXPECT_TRUE(store.IsOpen());
      return std::make_shared<ReleaseProbe>(&released_on, &release_order, id);
    }));
  }
  EXPECT_NE(installed_on, std::this_thread::get_id());

  host.Stop();
  EXPECT_FALSE(host.IsRunning());
  EXPECT_EQ(released_on, installed_on);
  EXPECT_EQ(release_order, (std::vector<int>{3, 2, 1}));
  host.Stop();
  std::filesystem::remove_all(std::filesystem::path(db).parent_path());
}

TEST(TidlWorkerHostTest, ReleasesBindingsOnWorkerWhenSchedulingFails) {
  const std::string db = FreshDbPath("dali_tidl_host_fault_test");
  TidlWorkerHost host("tidl-host-fault");
  for (int round = 0; round < 2; ++round) {
    SCOPED_TRACE(round);
    ASSERT_TRUE(host.Start(db));
    std::thread::id released_on;
    std::vector<int> release_order;
    StateStore* worker_store = nullptr;
    for (int id = 1; id <= 3; ++id) {
      ASSERT_TRUE(host.Install([&, id](StateStore& store) {
        worker_store = &store;
        return std::make_shared<ReleaseProbe>(&released_on, &release_order, id);
      }));
    }
    const std::thread::id worker_thread = host.Worker().ThreadId();
    {
      IdleFault fault(1);
      fault.Release();
      host.Stop();
    }
    EXPECT_EQ(release_order, (std::vector<int>{3, 2, 1}));
    EXPECT_EQ(released_on, worker_thread);
    EXPECT_FALSE(worker_store->IsOpen());
    if (HasFailure()) break;  // Bindings refer to this scope.
  }
  std::filesystem::remove_all(std::filesystem::path(db).parent_path());
}

TEST_F(TidlWorkerHostDeathTest, DestructionOnWorkerThreadReleasesBindings) {
  GTEST_FLAG_SET(death_test_style, "fast");
  const std::string db = FreshDbPath("dali_tidl_host_self_destroy_test");
  EXPECT_EXIT(
      {
        ExitAfter(std::chrono::seconds(10));
        static std::unique_ptr<TidlWorkerHost> host;
        host = std::make_unique<TidlWorkerHost>("tidl-host-self");
        if (!host->Start(db)) std::exit(2);
        destroyed_tasks = 0;
        std::thread::id released_on;
        std::vector<int> order;
        host->Install([&](StateStore&) {
          GSource* source = g_timeout_source_new(20);
          g_source_set_callback(
              source,
              [](gpointer) -> gboolean {
                host.reset();
                return G_SOURCE_REMOVE;
              },
              nullptr, nullptr);
          g_source_attach(source, g_main_context_get_thread_default());
          g_source_unref(source);
          return std::make_shared<ReleaseProbe>(&released_on, &order, 1);
        });
        if (!WaitUntil([] { return destroyed_tasks.load() == 1; })) {
          std::_Exit(4);
        }
        std::_Exit(order.size() == 1 ? 0 : 5);
      },
      ::testing::ExitedWithCode(0), "");
  std::filesystem::remove_all(std::filesystem::path(db).parent_path());
}

TEST(TidlWorkerHostTest, RejectsFailedInstallers) {
  const std::string db = FreshDbPath("dali_tidl_host_fail_test");
  TidlWorkerHost host("tidl-host-fail");
  ASSERT_TRUE(host.Start(db));
  EXPECT_FALSE(host.Install(nullptr));
  EXPECT_FALSE(
      host.Install([](StateStore&) { return TidlWorkerHost::Bindings(); }));
  EXPECT_FALSE(host.Install([](StateStore&) -> TidlWorkerHost::Bindings {
    throw std::runtime_error("listen failed");
  }));
  EXPECT_TRUE(host.IsRunning());
  host.Stop();
  std::filesystem::remove_all(std::filesystem::path(db).parent_path());
}

TEST(TidlWorkerHostTest, StartFailsCleanlyWhenStoreCannotOpen) {
  TidlWorkerHost host("tidl-host-badpath");
  EXPECT_FALSE(host.Start("/proc/dali-action-provider/denied/state.db"));
  EXPECT_FALSE(host.IsRunning());
}

TEST(TidlWorkerHostTest, WorkerAndMainConnectionsWriteConcurrently) {
  const std::string db = FreshDbPath("dali_tidl_host_wal_test");
  StateStore main_store;
  ASSERT_TRUE(main_store.Open(db));
  const uint64_t gen0 = main_store.Generation();

  TidlWorkerHost host("tidl-host-wal");
  ASSERT_TRUE(host.Start(db));
  StateStore* worker_store = nullptr;
  ASSERT_TRUE(host.Install([&](StateStore& store) {
    worker_store = &store;
    return std::make_shared<int>(0);
  }));
  ASSERT_NE(worker_store, nullptr);
  EXPECT_NE(worker_store, &main_store);

  constexpr int kWrites = 150;
  std::atomic<int> worker_ok{0};
  std::thread installer([&] {
    host.Install([&](StateStore& store) {
      for (int i = 0; i < kWrites; ++i) {
        if (store.SetValue("w." + std::to_string(i), "worker")) ++worker_ok;
      }
      return std::make_shared<int>(0);
    });
  });
  int main_ok = 0;
  for (int i = 0; i < kWrites; ++i) {
    if (main_store.SetValue("m." + std::to_string(i), "main")) {
      ++main_ok;
    }
  }
  installer.join();
  host.Stop();

  EXPECT_EQ(main_ok, kWrites);
  EXPECT_EQ(worker_ok.load(), kWrites);
  EXPECT_EQ(main_store.GetValue("w.0"), "worker");
  EXPECT_EQ(main_store.GetValue("w." + std::to_string(kWrites - 1)), "worker");
  EXPECT_EQ(main_store.Generation(), gen0 + 2 * kWrites);
  main_store.Close();
  std::filesystem::remove_all(std::filesystem::path(db).parent_path());
}

}  // namespace
}  // namespace action_common
