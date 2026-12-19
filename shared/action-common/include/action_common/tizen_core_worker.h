#pragma once

#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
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
// - Stop() runs every job queued before it, then quits and joins the task.
//   Jobs posted after Stop() began are rejected.
class TizenCoreWorker {
 public:
  using Job = std::function<void()>;

  explicit TizenCoreWorker(std::string name);
  ~TizenCoreWorker();

  TizenCoreWorker(const TizenCoreWorker&) = delete;
  TizenCoreWorker& operator=(const TizenCoreWorker&) = delete;

  bool Start();
  void Stop();
  bool IsRunning() const;
  bool IsCurrentThread() const;
  std::thread::id ThreadId() const;
  const std::string& Name() const { return name_; }

  // Queues job on the worker thread. Returns false when not running.
  bool Post(Job job);

  // Runs job on the worker thread and waits for it. Runs inline when called
  // on the worker thread. Returns false when not running or job threw.
  bool InvokeSync(const Job& job);

 private:
  static bool OnDrain(void* user_data);
  bool Enqueue(Job job, bool allow_while_stopping);
  void DrainQueue();

  std::string name_;
  void* task_ = nullptr;  // tizen_core_task_h
  void* core_ = nullptr;  // tizen_core_h
  bool core_initialized_ = false;

  mutable std::mutex mutex_;
  std::deque<Job> queue_;
  bool accepting_ = false;
  bool drain_scheduled_ = false;
  std::thread::id thread_id_;
};

}  // namespace action_common
