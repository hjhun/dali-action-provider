#include <dlfcn.h>
#include <glib-unix.h>
#include <gtest/gtest.h>
#include <tizen_core.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "service_common/idle_timer.h"
#include "service_common/service_app_base.h"

namespace {
// Fails every second call from the first one on, so each worker that is
// stopped meanwhile fails once.
std::atomic<bool> add_idle_fails{false};
std::atomic<int> add_idle_calls{0};
}  // namespace

// Fault injection for the statically linked workers under test.
extern "C" int tizen_core_add_idle_job(tizen_core_h core,
                                       tizen_core_task_cb callback,
                                       void* user_data,
                                       tizen_core_source_h* source) {
  if (add_idle_fails && add_idle_calls++ % 2 == 0) {
    return TIZEN_CORE_ERROR_OUT_OF_MEMORY;
  }
  static auto* real = reinterpret_cast<decltype(&tizen_core_add_idle_job)>(
      dlsym(RTLD_NEXT, "tizen_core_add_idle_job"));
  return real(core, callback, user_data, source);
}

namespace service_common {
namespace {

using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

// A main loop whose time only passes in Advance().
class FakeLoop {
 public:
  IdleTimer::RunAfter RunAfter() {
    return [this](milliseconds delay, std::function<void()> fn) {
      timers_.push_back({now_ + delay, std::move(fn)});
      ++armed_;
    };
  }
  IdleTimer::Now Now() {
    return [this] { return now_; };
  }
  void Advance(milliseconds by) {
    const auto end = now_ + by;
    for (;;) {
      auto next = timers_.end();
      for (auto it = timers_.begin(); it != timers_.end(); ++it) {
        if (it->at <= end && (next == timers_.end() || it->at < next->at)) {
          next = it;
        }
      }
      if (next == timers_.end()) break;
      now_ = std::max(now_, next->at);
      auto fn = std::move(next->fn);
      timers_.erase(next);
      fn();
    }
    now_ = end;
  }
  size_t Pending() const { return timers_.size(); }
  int Armed() const { return armed_; }

 private:
  struct Timer {
    Clock::time_point at;
    std::function<void()> fn;
  };
  Clock::time_point now_{};
  std::vector<Timer> timers_;
  int armed_ = 0;
};

class IdleTimerTest : public ::testing::Test {
 protected:
  std::unique_ptr<IdleTimer> Make(int timeout_ms) {
    return std::make_unique<IdleTimer>(
        milliseconds(timeout_ms), [this] { ++expired_; }, loop_.RunAfter(),
        loop_.Now());
  }
  FakeLoop loop_;
  int expired_ = 0;
};

TEST_F(IdleTimerTest, ExpiresOnceAfterThePeriod) {
  auto timer = Make(1000);
  loop_.Advance(milliseconds(5000));
  EXPECT_EQ(expired_, 0) << "not started";
  timer->Start();
  loop_.Advance(milliseconds(999));
  EXPECT_EQ(expired_, 0);
  loop_.Advance(milliseconds(1));
  EXPECT_EQ(expired_, 1);
  {
    IdleTimer::Activity late(*timer);
  }
  loop_.Advance(milliseconds(5000));
  EXPECT_EQ(expired_, 1);
}

TEST_F(IdleTimerTest, ActivityRestartsThePeriod) {
  auto timer = Make(1000);
  timer->Start();
  loop_.Advance(milliseconds(900));
  {
    IdleTimer::Activity request(*timer);
  }
  loop_.Advance(milliseconds(999));
  EXPECT_EQ(expired_, 0);
  loop_.Advance(milliseconds(1));
  EXPECT_EQ(expired_, 1);
}

TEST_F(IdleTimerTest, DoesNotExpireDuringOverlappingActivities) {
  auto timer = Make(1000);
  timer->BeginActivity();  // Also counts when it began before Start().
  timer->Start();
  loop_.Advance(milliseconds(3000));
  timer->BeginActivity();
  timer->EndActivity();
  loop_.Advance(milliseconds(3000));
  EXPECT_EQ(expired_, 0);
  EXPECT_EQ(loop_.Pending(), 0u) << "no wakeups while busy";
  timer->EndActivity();
  loop_.Advance(milliseconds(1000));
  EXPECT_EQ(expired_, 1);
}

TEST_F(IdleTimerTest, FrequentActivityDoesNotPileUpTimers) {
  auto timer = Make(1000);
  timer->Start();
  for (int i = 0; i < 100; ++i) {
    IdleTimer::Activity request(*timer);
    loop_.Advance(milliseconds(1));
  }
  EXPECT_EQ(loop_.Pending(), 1u);
  EXPECT_EQ(loop_.Armed(), 1);
  EXPECT_EQ(expired_, 0);
}

TEST_F(IdleTimerTest, StoppedDestroyedOrDisabledTimerNeverExpires) {
  auto stopped = Make(1000);
  stopped->Start();
  stopped->Stop();
  auto destroyed = Make(1000);
  destroyed->Start();
  destroyed.reset();
  auto disabled = Make(0);
  disabled->Start();
  loop_.Advance(milliseconds(5000));
  EXPECT_EQ(expired_, 0);
}

// Runs the default main loop, as service_app_main() does.
bool RunLoopUntil(const std::function<bool()>& done, milliseconds limit) {
  const auto deadline = Clock::now() + limit;
  while (!done()) {
    if (Clock::now() > deadline) return false;
    g_main_context_iteration(nullptr, FALSE);
    std::this_thread::sleep_for(milliseconds(1));
  }
  return true;
}

// Stands in for an rpc-port connection: a socket whose requests are handled
// by a callback on the thread-default context of the thread that listens.
class FakePort {
 public:
  explicit FakePort(std::function<void()> handler)
      : handler_(std::move(handler)) {
    EXPECT_EQ(pipe(fds_), 0);
  }
  ~FakePort() {
    if (source_ != nullptr) {
      g_source_destroy(source_);
      g_source_unref(source_);
    }
    close(fds_[0]);
    close(fds_[1]);
  }
  void Listen() {
    source_ = g_unix_fd_source_new(fds_[0], G_IO_IN);
    GUnixFDSourceFunc on_readable = [](gint fd, GIOCondition, gpointer data) {
      char byte = 0;
      EXPECT_EQ(read(fd, &byte, 1), 1);
      static_cast<FakePort*>(data)->handler_();
      return static_cast<gboolean>(G_SOURCE_CONTINUE);
    };
    g_source_set_callback(source_, G_SOURCE_FUNC(on_readable), this, nullptr);
    g_source_attach(source_, g_main_context_get_thread_default());
  }
  void Request() { EXPECT_EQ(write(fds_[1], "r", 1), 1); }

 private:
  std::function<void()> handler_;
  int fds_[2] = {-1, -1};
  GSource* source_ = nullptr;
};

class IdleService : public ServiceAppBase {
 public:
  explicit IdleService(milliseconds timeout)
      : ServiceAppBase("org.tizen.test", timeout) {}
  ~IdleService() override { HandleTerminate(); }

  std::atomic<int> handled{0};
  std::atomic<bool> hold{false};
  int exits = 0;
  std::optional<Clock::time_point> exited_at;
  std::thread::id exit_thread;
  FakePort tidl{[this] { Handle(); }};
  FakePort bridge{[this] { Handle(); }};

 protected:
  bool OnServiceCreate() override {
    return InstallTidlBindings([this](action_common::StateStore&) {
             tidl.Listen();
             return std::make_shared<int>(0);
           }) &&
           EnablePluginBridge([this](action_common::StateStore&) {
             bridge.Listen();
             return plugin_common::PluginDispatchFn(
                 [](const plugin_common::PluginRequest&) {
                   return plugin_common::PluginResponse::Ok();
                 });
           });
  }
  void OnIdle() override {
    ++exits;
    exited_at = Clock::now();
    exit_thread = std::this_thread::get_id();
  }

 private:
  void Handle() {
    while (hold) std::this_thread::sleep_for(milliseconds(1));
    ++handled;
  }
};

// Records which binding was released, and on which thread.
class ReopenedService : public ServiceAppBase {
 public:
  ReopenedService() : ServiceAppBase("org.tizen.test", milliseconds(50)) {}
  ~ReopenedService() override { HandleTerminate(); }

  std::vector<std::string> released;
  std::vector<std::thread::id> workers;
  std::vector<std::thread::id> released_on;
  int exits = 0;

 protected:
  bool OnServiceCreate() override {
    return InstallTidlBindings(
               [this](action_common::StateStore&) { return Probe("model"); }) &&
           InstallTidlBindings(
               [this](action_common::StateStore&) { return Probe("stub"); }) &&
           EnablePluginBridge([this](action_common::StateStore&) {
             return plugin_common::PluginDispatchFn(
                 [probe =
                      Probe("bridge")](const plugin_common::PluginRequest&) {
                   return plugin_common::PluginResponse::Ok();
                 });
           });
  }
  void OnIdle() override { ++exits; }

 private:
  std::shared_ptr<void> Probe(std::string name) {
    workers.push_back(std::this_thread::get_id());
    return std::shared_ptr<void>(this, [this, name](void*) {
      released.push_back(name);
      released_on.push_back(std::this_thread::get_id());
    });
  }
};

class ServiceIdleExitTest : public ::testing::Test {
 protected:
  void SetUp() override {
    dir_ = std::filesystem::temp_directory_path() / "dali_action_idle_test";
    std::filesystem::remove_all(dir_);
    unsetenv(kServiceIdleTimeoutEnv);
  }
  void TearDown() override {
    unsetenv(kServiceIdleTimeoutEnv);
    std::filesystem::remove_all(dir_);
  }
  std::string Db() const { return (dir_ / "state.db").string(); }
  std::filesystem::path dir_;
};

TEST_F(ServiceIdleExitTest, ExitsOnTheMainThreadWhenNothingIsRequested) {
  IdleService service(milliseconds(50));
  ASSERT_TRUE(service.HandleCreate(Db()));
  EXPECT_TRUE(
      RunLoopUntil([&] { return service.exits > 0; }, milliseconds(3000)));
  EXPECT_EQ(service.exit_thread, std::this_thread::get_id());
}

TEST_F(ServiceIdleExitTest, StaysWhileARequestIsHandledOnEitherWorker) {
  for (const bool on_bridge : {false, true}) {
    SCOPED_TRACE(on_bridge ? "bridge" : "tidl");
    IdleService service(milliseconds(100));
    service.hold = true;
    ASSERT_TRUE(service.HandleCreate(Db()));
    (on_bridge ? service.bridge : service.tidl).Request();
    RunLoopUntil([] { return false; }, milliseconds(400));
    EXPECT_EQ(service.exits, 0);
    EXPECT_EQ(service.handled, 0);

    const auto released_at = Clock::now();
    service.hold = false;
    ASSERT_TRUE(
        RunLoopUntil([&] { return service.exits > 0; }, milliseconds(3000)));
    EXPECT_EQ(service.handled, 1);
    EXPECT_GE(*service.exited_at - released_at, milliseconds(100));
  }
}

TEST_F(ServiceIdleExitTest, ANewRequestRestartsThePeriod) {
  IdleService service(milliseconds(300));
  ASSERT_TRUE(service.HandleCreate(Db()));
  RunLoopUntil([] { return false; }, milliseconds(200));
  const auto requested_at = Clock::now();
  service.tidl.Request();
  ASSERT_TRUE(
      RunLoopUntil([&] { return service.exits > 0; }, milliseconds(3000)));
  EXPECT_EQ(service.handled, 1);
  EXPECT_GE(*service.exited_at - requested_at, milliseconds(300));
}

TEST_F(ServiceIdleExitTest, EnvironmentOverridesTheTimeout) {
  const auto exits = [this](const char* value, milliseconds timeout,
                            milliseconds limit) {
    setenv(kServiceIdleTimeoutEnv, value, 1);
    IdleService service(timeout);
    EXPECT_TRUE(service.HandleCreate(Db()));
    return RunLoopUntil([&] { return service.exits > 0; }, limit);
  };
  EXPECT_TRUE(exits("50", kDefaultServiceIdleTimeout, milliseconds(3000)));
  EXPECT_FALSE(exits("0", milliseconds(50), milliseconds(200)));
  for (const char* invalid : {"", "abc", "50ms", "-1", "99999999999999999"}) {
    EXPECT_TRUE(exits(invalid, milliseconds(50), milliseconds(3000)))
        << "'" << invalid << "' must leave the default in place";
  }
}

TEST_F(ServiceIdleExitTest, DoesNotExitAfterTermination) {
  IdleService service(milliseconds(50));
  ASSERT_TRUE(service.HandleCreate(Db()));
  service.HandleTerminate();
  RunLoopUntil([] { return false; }, milliseconds(200));
  EXPECT_EQ(service.exits, 0);
}

TEST_F(ServiceIdleExitTest, ReopenedServiceExitsAfterAFailureDuringItsStop) {
  ReopenedService service;
  ASSERT_TRUE(service.HandleCreate(Db()));
  add_idle_fails = true;
  service.HandleTerminate();
  add_idle_fails = false;
  EXPECT_EQ(service.released,
            (std::vector<std::string>{"bridge", "stub", "model"}));
  ASSERT_EQ(service.workers.size(), 3u);
  EXPECT_EQ(service.released_on,
            (std::vector<std::thread::id>{
                service.workers[2], service.workers[1], service.workers[0]}));

  ASSERT_TRUE(service.HandleCreate(Db()));
  EXPECT_TRUE(
      RunLoopUntil([&] { return service.exits > 0; }, milliseconds(3000)));
}

}  // namespace
}  // namespace service_common
