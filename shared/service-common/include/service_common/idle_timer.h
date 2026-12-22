#pragma once

#include <chrono>
#include <functional>
#include <memory>

namespace service_common {

// Calls back once after a period without any activity.
//
// BeginActivity()/EndActivity() may be called from any thread and may nest or
// overlap. The period starts when the last activity ends. The callback runs
// where run_after runs its functions, which is also the only thread that may
// call Start() and Stop(). It waits on one-shot timers only: there is no
// periodic wakeup, and none at all while an activity is going on.
class IdleTimer {
 public:
  using Clock = std::chrono::steady_clock;
  using RunAfter =
      std::function<void(std::chrono::milliseconds, std::function<void()>)>;
  using Now = std::function<Clock::time_point()>;

  // Runs fn on the default GLib main loop.
  static void RunOnMainLoopAfter(std::chrono::milliseconds delay,
                                 std::function<void()> fn);

  // A timeout of zero or less disables the timer.
  IdleTimer(std::chrono::milliseconds timeout, std::function<void()> on_idle,
            RunAfter run_after = RunOnMainLoopAfter, Now now = Clock::now);
  ~IdleTimer();

  IdleTimer(const IdleTimer&) = delete;
  IdleTimer& operator=(const IdleTimer&) = delete;

  void Start();
  // on_idle is not called after this.
  void Stop();

  void BeginActivity();
  void EndActivity();

  // Keeps a timer from expiring while in scope.
  class Activity {
   public:
    explicit Activity(IdleTimer& timer) : timer_(timer) {
      timer_.BeginActivity();
    }
    ~Activity() { timer_.EndActivity(); }
    Activity(const Activity&) = delete;
    Activity& operator=(const Activity&) = delete;

   private:
    IdleTimer& timer_;
  };

 private:
  // Outlives this object while a function given to run_after is pending.
  class State;
  std::shared_ptr<State> state_;
};

}  // namespace service_common
