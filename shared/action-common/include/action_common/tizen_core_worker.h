#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <thread>

namespace action_common {

// Owns one tizen-core task thread (tizen_core_task_create(use_thread=true)).
//
// The task thread pushes its own GMainContext as the thread-default context,
// so rpc-port stubs created and listened on this thread dispatch their
// connect/receive callbacks here instead of on the DALi/UI main loop.
//
// Thread contract:
// - Start()/Stop() are called by the owner thread, never from the worker.
// - Post()/InvokeSync() may be called from any thread. Jobs run in FIFO order.
// - An accepted job runs exactly once, unless the worker is destroyed on its
//   own thread. tizen-core can only refuse the start of a worker.
// - Stop() runs every job queued before it, then quits and joins the task.
//   Jobs posted after Stop() began are rejected.
// - Destruction on the worker thread drops the queued jobs and leaves joining
//   the task to a helper thread, since a thread cannot join itself.
class TizenCoreWorker {
 public:
  using Job = std::function<void()>;
  static constexpr size_t kDefaultMaxQueueSize = 2048;

  explicit TizenCoreWorker(std::string name,
                           size_t max_queue_size = kDefaultMaxQueueSize);
  ~TizenCoreWorker();

  TizenCoreWorker(const TizenCoreWorker&) = delete;
  TizenCoreWorker& operator=(const TizenCoreWorker&) = delete;

  bool Start();
  // last_job runs on the worker thread after all other jobs. Use it to release
  // what belongs to that thread: unlike a job of its own, it cannot be refused
  // or followed by another one. It does not run when the worker is not running.
  void Stop(Job last_job = {});
  bool IsRunning() const;
  bool IsCurrentThread() const;
  std::thread::id ThreadId() const;
  const std::string& Name() const;

  // Queues job on the worker thread. Returns false when not running or when
  // the bounded queue is full; the job is then destroyed without running.
  bool Post(Job job);

  // Runs job on the worker thread and waits for it. Runs inline when called
  // on the worker thread. Returns false when not running, the bounded queue is
  // full, the job threw, or it was dropped because the worker was destroyed on
  // its own thread.
  bool InvokeSync(const Job& job);

 private:
  class Impl;
  // Shared with calls in progress and with the helper thread that finishes a
  // destruction on the worker.
  std::shared_ptr<Impl> impl_;
};

}  // namespace action_common
