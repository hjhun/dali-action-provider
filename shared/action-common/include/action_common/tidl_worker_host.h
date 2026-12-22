#pragma once

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "action_common/state_store.h"
#include "action_common/tizen_core_worker.h"

namespace action_common {

// Owns worker-side objects (domain model, generated stubs) and destroys them
// in reverse creation order, so stubs go away before the model they use.
class TidlBindingSet {
 public:
  TidlBindingSet() = default;
  ~TidlBindingSet() {
    while (!items_.empty()) items_.pop_back();
  }

  TidlBindingSet(const TidlBindingSet&) = delete;
  TidlBindingSet& operator=(const TidlBindingSet&) = delete;

  template <typename T>
  T& Keep(std::unique_ptr<T> object) {
    T& ref = *object;
    items_.push_back(std::shared_ptr<void>(std::move(object)));
    return ref;
  }

 private:
  std::vector<std::shared_ptr<void>> items_;
};

// Hosts TIDL stub bindings (generated rpc-port stubs, their domain models and
// any plugin bridge server) on a TizenCoreWorker thread.
//
// The worker owns a separate StateStore connection to the same SQLite WAL
// database, so worker-side models never share a sqlite3 handle or transaction
// state with the UI/main thread. WAL lets both connections read concurrently;
// writes serialize through BEGIN IMMEDIATE + busy_timeout.
//
// Bindings are created, used and destroyed on the worker thread, in reverse
// install order, before the worker StateStore closes.
class TidlWorkerHost {
 public:
  using Bindings = std::shared_ptr<void>;
  using Installer = std::function<Bindings(StateStore& worker_store)>;

  explicit TidlWorkerHost(std::string task_name);
  ~TidlWorkerHost();

  TidlWorkerHost(const TidlWorkerHost&) = delete;
  TidlWorkerHost& operator=(const TidlWorkerHost&) = delete;

  // Starts the worker and opens the worker-owned StateStore at db_path.
  bool Start(const std::string& db_path);

  // Runs installer on the worker thread and keeps the returned bindings
  // alive until Stop(). Returns false when the host is not running, the
  // installer throws, or it returns nullptr.
  bool Install(const Installer& installer);

  // Owner thread only. Releases bindings on the worker thread, closes the
  // worker StateStore and joins the worker. Safe to call repeatedly.
  void Stop();

  bool IsRunning() const { return worker_.IsRunning(); }
  const TizenCoreWorker& Worker() const { return worker_; }

 private:
  TizenCoreWorker worker_;
  StateStore store_;                // Touched only on the worker thread.
  std::vector<Bindings> bindings_;  // Touched only on the worker thread.
};

}  // namespace action_common
