#include "service_common/idle_timer.h"

#include <glib.h>

#include <mutex>
#include <utility>

namespace service_common {

class IdleTimer::State : public std::enable_shared_from_this<State> {
 public:
  State(std::chrono::milliseconds timeout, std::function<void()> on_idle,
        RunAfter run_after, Now now)
      : timeout_(timeout),
        on_idle_(std::move(on_idle)),
        run_after_(std::move(run_after)),
        now_(std::move(now)) {}

  void Start() {
    std::unique_lock<std::mutex> lock(mutex_);
    running_ = timeout_.count() > 0;
    idle_since_ = now_();
    ArmIfIdle(std::move(lock));
  }

  void Stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    running_ = false;
  }

  void BeginActivity() {
    std::lock_guard<std::mutex> lock(mutex_);
    ++activities_;
  }

  void EndActivity() {
    std::unique_lock<std::mutex> lock(mutex_);
    if (--activities_ > 0) return;
    idle_since_ = now_();
    ArmIfIdle(std::move(lock));
  }

 private:
  // At most one timer is pending. One that was armed before the last activity
  // fires early and is then armed again for the rest of the period.
  void ArmIfIdle(std::unique_lock<std::mutex> lock) {
    if (!running_ || activities_ > 0 || armed_) return;
    armed_ = true;
    const auto left = std::chrono::ceil<std::chrono::milliseconds>(
        idle_since_ + timeout_ - now_());
    lock.unlock();
    run_after_(left, [weak = weak_from_this()] {
      if (const auto self = weak.lock()) self->OnTimer();
    });
  }

  void OnTimer() {
    std::unique_lock<std::mutex> lock(mutex_);
    armed_ = false;
    if (!running_ || activities_ > 0) return;
    if (now_() - idle_since_ < timeout_) {
      ArmIfIdle(std::move(lock));
      return;
    }
    running_ = false;
    lock.unlock();
    on_idle_();
  }

  const std::chrono::milliseconds timeout_;
  const std::function<void()> on_idle_;
  const RunAfter run_after_;
  const Now now_;

  std::mutex mutex_;
  bool running_ = false;
  bool armed_ = false;
  int activities_ = 0;
  Clock::time_point idle_since_;
};

void IdleTimer::RunOnMainLoopAfter(std::chrono::milliseconds delay,
                                   std::function<void()> fn) {
  using Function = std::function<void()>;
  g_timeout_add_full(
      G_PRIORITY_DEFAULT, static_cast<guint>(delay.count()),
      [](gpointer data) -> gboolean {
        (*static_cast<Function*>(data))();
        return G_SOURCE_REMOVE;
      },
      new Function(std::move(fn)),
      [](gpointer data) { delete static_cast<Function*>(data); });
}

IdleTimer::IdleTimer(std::chrono::milliseconds timeout,
                     std::function<void()> on_idle, RunAfter run_after, Now now)
    : state_(std::make_shared<State>(timeout, std::move(on_idle),
                                     std::move(run_after), std::move(now))) {}

IdleTimer::~IdleTimer() { Stop(); }

void IdleTimer::Start() { state_->Start(); }
void IdleTimer::Stop() { state_->Stop(); }
void IdleTimer::BeginActivity() { state_->BeginActivity(); }
void IdleTimer::EndActivity() { state_->EndActivity(); }

}  // namespace service_common
