#include <glib.h>
#include <gtest/gtest.h>

#include <atomic>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include "action_common/state_store.h"
#include "action_common/tidl_worker_host.h"
#include "action_common/tizen_core_worker.h"

namespace action_common {
namespace {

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
  for (int i = 0; i < kWrites; ++i) {
    host.Worker().Post([&, i] {
      if (worker_store->SetValue("w." + std::to_string(i), "worker")) {
        ++worker_ok;
      }
    });
  }
  int main_ok = 0;
  for (int i = 0; i < kWrites; ++i) {
    if (main_store.SetValue("m." + std::to_string(i), "main")) {
      ++main_ok;
    }
  }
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
