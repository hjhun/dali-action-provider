#include "action_common/tizen_core_worker.h"

#include <tizen_core.h>

#include <exception>
#include <future>
#include <utility>

#include "action_common/trace_log.h"

namespace action_common {
namespace {

void RunContained(const TizenCoreWorker::Job& job, const std::string& name,
                  bool* ok) {
  try {
    job();
    if (ok != nullptr) *ok = true;
  } catch (const std::exception& e) {
    TraceErr("tidl_worker_err", name, std::string("job_exception=") + e.what());
  } catch (...) {
    TraceErr("tidl_worker_err", name, "job_exception=unknown");
  }
}

}  // namespace

TizenCoreWorker::TizenCoreWorker(std::string name) : name_(std::move(name)) {}

TizenCoreWorker::~TizenCoreWorker() { Stop(); }

bool TizenCoreWorker::Start() {
  if (IsRunning()) return true;

  tizen_core_init();
  core_initialized_ = true;

  tizen_core_task_h task = nullptr;
  int ret = tizen_core_task_create(name_.c_str(), true, &task);
  if (ret != TIZEN_CORE_ERROR_NONE || task == nullptr) {
    TraceErr("tidl_worker_err", name_,
             "tizen_core_task_create=" + std::to_string(ret));
    tizen_core_shutdown();
    core_initialized_ = false;
    return false;
  }

  tizen_core_h core = nullptr;
  ret = tizen_core_task_get_tizen_core(task, &core);
  if (ret == TIZEN_CORE_ERROR_NONE) ret = tizen_core_task_run(task);
  if (ret != TIZEN_CORE_ERROR_NONE || core == nullptr) {
    TraceErr("tidl_worker_err", name_,
             "tizen_core_task_run=" + std::to_string(ret));
    tizen_core_task_destroy(task);
    tizen_core_shutdown();
    core_initialized_ = false;
    return false;
  }

  {
    std::lock_guard<std::mutex> lock(mutex_);
    task_ = task;
    core_ = core;
    accepting_ = true;
    drain_scheduled_ = false;
  }

  std::thread::id worker_id;
  if (!InvokeSync([&worker_id] { worker_id = std::this_thread::get_id(); })) {
    TraceErr("tidl_worker_err", name_, "first_job_failed");
    Stop();
    return false;
  }
  {
    std::lock_guard<std::mutex> lock(mutex_);
    thread_id_ = worker_id;
  }
  TraceOk("tidl_worker_started", name_, "");
  return true;
}

void TizenCoreWorker::Stop() {
  void* task = nullptr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (task_ == nullptr) return;
    if (std::this_thread::get_id() == thread_id_) {
      // Joining the task from its own thread would deadlock.
      TraceErr("tidl_worker_err", name_, "stop_on_worker_thread");
      return;
    }
    accepting_ = false;
    task = task_;
  }

  // Barrier: runs after every job queued before accepting_ became false.
  std::promise<void> drained;
  auto drained_future = drained.get_future();
  if (Enqueue([&drained] { drained.set_value(); }, true)) {
    drained_future.wait();
  }

  tizen_core_task_quit(static_cast<tizen_core_task_h>(task));
  tizen_core_task_destroy(static_cast<tizen_core_task_h>(task));

  std::deque<Job> dropped;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    task_ = nullptr;
    core_ = nullptr;
    thread_id_ = std::thread::id();
    drain_scheduled_ = false;
    dropped.swap(queue_);
  }
  if (core_initialized_) {
    tizen_core_shutdown();
    core_initialized_ = false;
  }
  TraceOk("tidl_worker_stopped", name_,
          "dropped=" + std::to_string(dropped.size()));
}

bool TizenCoreWorker::IsRunning() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return task_ != nullptr && accepting_;
}

bool TizenCoreWorker::IsCurrentThread() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return task_ != nullptr && std::this_thread::get_id() == thread_id_;
}

std::thread::id TizenCoreWorker::ThreadId() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return thread_id_;
}

bool TizenCoreWorker::Post(Job job) {
  if (!job) return false;
  return Enqueue(std::move(job), false);
}

bool TizenCoreWorker::InvokeSync(const Job& job) {
  if (!job) return false;
  if (IsCurrentThread()) {
    bool ok = false;
    RunContained(job, name_, &ok);
    return ok;
  }

  std::promise<bool> done;
  auto done_future = done.get_future();
  const bool queued = Enqueue(
      [&job, &done, this] {
        bool ok = false;
        RunContained(job, name_, &ok);
        done.set_value(ok);
      },
      false);
  if (!queued) return false;
  return done_future.get();
}

bool TizenCoreWorker::Enqueue(Job job, bool allow_while_stopping) {
  bool schedule = false;
  void* core = nullptr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (core_ == nullptr || (!accepting_ && !allow_while_stopping)) {
      return false;
    }
    queue_.push_back(std::move(job));
    if (!drain_scheduled_) {
      drain_scheduled_ = true;
      schedule = true;
      core = core_;
    }
  }
  if (!schedule) return true;

  // tizen-core attaches the idle source to the task's GMainContext, which is
  // safe from any thread and wakes the task loop.
  tizen_core_source_h source = nullptr;
  const int ret =
      tizen_core_add_idle_job(static_cast<tizen_core_h>(core),
                              &TizenCoreWorker::OnDrain, this, &source);
  if (ret == TIZEN_CORE_ERROR_NONE) return true;

  TraceErr("tidl_worker_err", name_,
           "tizen_core_add_idle_job=" + std::to_string(ret));
  std::lock_guard<std::mutex> lock(mutex_);
  drain_scheduled_ = false;
  queue_.pop_back();
  return false;
}

bool TizenCoreWorker::OnDrain(void* user_data) {
  static_cast<TizenCoreWorker*>(user_data)->DrainQueue();
  return false;  // One-shot: Enqueue() schedules the next drain.
}

void TizenCoreWorker::DrainQueue() {
  for (;;) {
    Job job;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (queue_.empty()) {
        drain_scheduled_ = false;
        return;
      }
      job = std::move(queue_.front());
      queue_.pop_front();
    }
    RunContained(job, name_, nullptr);
  }
}

}  // namespace action_common
