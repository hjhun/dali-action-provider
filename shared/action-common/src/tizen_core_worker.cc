#include "action_common/tizen_core_worker.h"

#include <glib.h>
#include <tizen_core.h>

#include <condition_variable>
#include <deque>
#include <exception>
#include <future>
#include <memory>
#include <mutex>
#include <system_error>
#include <utility>

#include "action_common/trace_log.h"
#include "tizen_core_worker_test_hooks.h"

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

class TizenCoreWorker::Impl {
 public:
  Impl(std::string name, size_t max_queue_size)
      : name_(std::move(name)),
        max_queue_size_(max_queue_size == 0 ? 1 : max_queue_size) {}

  bool Start();
  void Stop(Job last_job);
  // Rejects new jobs and drops the queued ones.
  void Abandon();
  bool IsRunning() const;
  bool IsCurrentThread() const;
  std::thread::id ThreadId() const;
  const std::string& Name() const { return name_; }
  bool Post(Job job);
  bool InvokeSync(const Job& job);

 private:
  static bool OnStarted(void* user_data);
  static gboolean OnWakeup(gpointer user_data);
  bool Enqueue(Job job);
  void PushLocked(Job job);
  void DrainQueue();
  void RemoveWakeup();
  void EndTask(tizen_core_task_h task);

  const std::string name_;
  const size_t max_queue_size_;
  bool core_initialized_ = false;

  mutable std::mutex mutex_;
  tizen_core_task_h task_ = nullptr;
  // Runs DrainQueue() on the task thread. It exists until the last job, and
  // waking it cannot fail, so a queued job is certain to run.
  GSource* wakeup_ = nullptr;
  std::condition_variable wakeup_ready_;
  std::deque<Job> queue_;
  bool accepting_ = false;
  std::thread::id thread_id_;
};

bool TizenCoreWorker::Impl::Start() {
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

  // Added before the task runs: tizen-core may otherwise still be using the
  // source when the task thread has already run and released it.
  tizen_core_h core = nullptr;
  tizen_core_source_h source = nullptr;
  ret = tizen_core_task_get_tizen_core(task, &core);
  if (ret == TIZEN_CORE_ERROR_NONE) {
    ret = tizen_core_add_idle_job(core, &Impl::OnStarted, this, &source);
  }
  if (ret == TIZEN_CORE_ERROR_NONE) ret = tizen_core_task_run(task);
  if (ret != TIZEN_CORE_ERROR_NONE) {
    TraceErr("tidl_worker_err", name_,
             "tizen_core_task_run=" + std::to_string(ret));
    EndTask(task);
    return false;
  }

  {
    std::unique_lock<std::mutex> lock(mutex_);
    wakeup_ready_.wait(lock, [this] { return wakeup_ != nullptr; });
    task_ = task;
    accepting_ = true;
  }
  TraceOk("tidl_worker_started", name_, "");
  return true;
}

// The task thread has its own GMainContext as the thread-default one.
bool TizenCoreWorker::Impl::OnStarted(void* user_data) {
  static GSourceFuncs funcs = {nullptr,
                               nullptr,
                               [](GSource*, GSourceFunc callback,
                                  gpointer data) { return callback(data); },
                               nullptr,
                               nullptr,
                               nullptr};
  auto* self = static_cast<Impl*>(user_data);
  GSource* wakeup = g_source_new(&funcs, sizeof(GSource));
  // Pending requests of the stubs go first, as with tizen-core idle jobs.
  g_source_set_priority(wakeup, G_PRIORITY_DEFAULT_IDLE);
  g_source_set_callback(wakeup, &Impl::OnWakeup, self, nullptr);
  g_source_attach(wakeup, g_main_context_get_thread_default());

  std::lock_guard<std::mutex> lock(self->mutex_);
  self->wakeup_ = wakeup;
  self->thread_id_ = std::this_thread::get_id();
  self->wakeup_ready_.notify_all();
  return false;
}

void TizenCoreWorker::Impl::EndTask(tizen_core_task_h task) {
  tizen_core_task_destroy(task);
  if (core_initialized_) {
    tizen_core_shutdown();
    core_initialized_ = false;
  }
}

void TizenCoreWorker::Impl::Stop(Job last_job) {
  auto done = std::make_shared<std::promise<void>>();
  auto done_future = done->get_future();
  tizen_core_task_h task = nullptr;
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
    // Runs after every job queued before accepting_ became false.
    PushLocked([this, last_job = std::move(last_job), done = std::move(done)] {
      if (last_job) RunContained(last_job, name_, nullptr);
      RemoveWakeup();
      done->set_value();
    });
  }
  done_future.wait();

  tizen_core_task_quit(task);
  EndTask(task);

  std::deque<Job> dropped;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    dropped.swap(queue_);
    task_ = nullptr;
    thread_id_ = std::thread::id();
  }
  TraceOk("tidl_worker_stopped", name_,
          "dropped=" + std::to_string(dropped.size()));
}

// Runs on the task thread. That thread frees the context at a time of its own,
// maybe after tizen_core_task_destroy(), so no other one can detach the source.
void TizenCoreWorker::Impl::RemoveWakeup() {
  GSource* wakeup = nullptr;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    wakeup = std::exchange(wakeup_, nullptr);
  }
  g_source_destroy(wakeup);
  g_source_unref(wakeup);
}

void TizenCoreWorker::Impl::Abandon() {
  std::deque<Job> dropped;  // Destroyed after the lock is released.
  std::lock_guard<std::mutex> lock(mutex_);
  accepting_ = false;
  dropped.swap(queue_);
}

bool TizenCoreWorker::Impl::IsRunning() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return task_ != nullptr && accepting_;
}

bool TizenCoreWorker::Impl::IsCurrentThread() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return task_ != nullptr && std::this_thread::get_id() == thread_id_;
}

std::thread::id TizenCoreWorker::Impl::ThreadId() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return thread_id_;
}

bool TizenCoreWorker::Impl::Post(Job job) {
  if (!job) return false;
  return Enqueue(std::move(job));
}

bool TizenCoreWorker::Impl::InvokeSync(const Job& job) {
  if (!job) return false;
  if (IsCurrentThread()) {
    bool ok = false;
    RunContained(job, name_, &ok);
    return ok;
  }

  // The queued job owns the promise: if it is dropped, the promise breaks and
  // the caller, whose stack the job refers to, stops waiting.
  auto done = std::make_shared<std::promise<bool>>();
  auto done_future = done->get_future();
  const bool queued = Enqueue([&job, done = std::move(done), this] {
    bool ok = false;
    RunContained(job, name_, &ok);
    done->set_value(ok);
  });
  if (!queued) return false;
  test_hooks::OnSyncJobQueued();
  try {
    return done_future.get();
  } catch (const std::future_error&) {
    test_hooks::OnSyncJobDropped();
    TraceErr("tidl_worker_err", name_, "sync_job_dropped");
    return false;
  }
}

// A rejected job is destroyed by the caller, without the lock: its captures
// may call back into this worker.
bool TizenCoreWorker::Impl::Enqueue(Job job) {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!accepting_) return false;
    if (queue_.size() < max_queue_size_) {
      PushLocked(std::move(job));
      return true;
    }
  }
  TraceErr("tidl_worker_err", name_,
           "queue_full=" + std::to_string(max_queue_size_));
  return false;
}

void TizenCoreWorker::Impl::PushLocked(Job job) {
  queue_.push_back(std::move(job));
  // Thread-safe, and wakes the context of the source if that is polling.
  g_source_set_ready_time(wakeup_, 0);
}

gboolean TizenCoreWorker::Impl::OnWakeup(gpointer user_data) {
  // Reset first: a job that is queued from here on wakes the source again.
  g_source_set_ready_time(g_main_current_source(), -1);
  static_cast<Impl*>(user_data)->DrainQueue();
  return G_SOURCE_CONTINUE;
}

void TizenCoreWorker::Impl::DrainQueue() {
  for (;;) {
    Job job;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (queue_.empty()) return;
      job = std::move(queue_.front());
      queue_.pop_front();
    }
    RunContained(job, name_, nullptr);
  }
}

TizenCoreWorker::TizenCoreWorker(std::string name, size_t max_queue_size)
    : impl_(std::make_shared<Impl>(std::move(name), max_queue_size)) {}

TizenCoreWorker::~TizenCoreWorker() {
  if (!impl_->IsCurrentThread()) {
    impl_->Stop({});
    return;
  }
  TraceErr("tidl_worker_err", impl_->Name(), "destroyed_on_worker_thread");
  impl_->Abandon();
  auto* keep_alive = new std::shared_ptr<Impl>(impl_);
  try {
    // The impl outlives the job that is running this destructor: it is only
    // released after Stop() has joined the task thread.
    std::thread([keep_alive] {
      (*keep_alive)->Stop({});
      delete keep_alive;
      test_hooks::OnDeferredStopDone();
    }).detach();
  } catch (const std::system_error& e) {
    // Leaking the idle task is the only safe choice left.
    TraceErr("tidl_worker_err", impl_->Name(),
             std::string("join_thread=") + e.what());
  }
}

bool TizenCoreWorker::Start() { return impl_->Start(); }
void TizenCoreWorker::Stop(Job last_job) { impl_->Stop(std::move(last_job)); }
bool TizenCoreWorker::IsRunning() const { return impl_->IsRunning(); }
bool TizenCoreWorker::IsCurrentThread() const {
  return impl_->IsCurrentThread();
}
std::thread::id TizenCoreWorker::ThreadId() const { return impl_->ThreadId(); }
const std::string& TizenCoreWorker::Name() const { return impl_->Name(); }
// A job may destroy this object before the call that queued it returns, so
// both calls hold the implementation.
bool TizenCoreWorker::Post(Job job) {
  const std::shared_ptr<Impl> impl = impl_;
  return impl->Post(std::move(job));
}
bool TizenCoreWorker::InvokeSync(const Job& job) {
  const std::shared_ptr<Impl> impl = impl_;
  return impl->InvokeSync(job);
}

}  // namespace action_common
