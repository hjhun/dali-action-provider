#pragma once

#include <atomic>
#include <functional>
#include <utility>

namespace action_common {

// Runs a function later through a poster. Requests made before it runs are
// served by that one run; a request made while it runs causes another run.
//
// Schedule() may be called from any thread. The poster must drop a posted
// function that would run after this object is destroyed.
class CoalescedTask {
 public:
  using Poster = std::function<void(std::function<void()>)>;

  CoalescedTask(Poster post, std::function<void()> run)
      : post_(std::move(post)), run_(std::move(run)) {}

  CoalescedTask(const CoalescedTask&) = delete;
  CoalescedTask& operator=(const CoalescedTask&) = delete;

  void Schedule() {
    if (pending_.exchange(true)) return;
    post_([this] {
      pending_.store(false);
      run_();
    });
  }

 private:
  const Poster post_;
  const std::function<void()> run_;
  std::atomic<bool> pending_{false};
};

}  // namespace action_common
