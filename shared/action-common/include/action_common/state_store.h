#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

struct sqlite3;

namespace action_common {

// SQLite WAL-mode key-value + domain-table store shared between
// <ui-application>, <service-application>, and bundled Plugin .so inside the
// same TPK package data directory.
class StateStore {
 public:
  using TxFn = std::function<bool(StateStore&)>;

  StateStore();
  ~StateStore();

  StateStore(const StateStore&) = delete;
  StateStore& operator=(const StateStore&) = delete;
  StateStore(StateStore&& other) noexcept;
  StateStore& operator=(StateStore&& other) noexcept;

  // Opens (creating parent directories if needed), enables WAL mode,
  // synchronous=NORMAL, busy_timeout=5000, and creates schema_meta/kv_store.
  bool Open(const std::string& db_path);
  void Close();
  bool IsOpen() const;
  const std::string& Path() const { return db_path_; }
  const std::string& LastError() const { return last_error_; }

  bool Exec(const std::string& sql);
  // Executes fn inside BEGIN IMMEDIATE ... COMMIT. Rolls back on false return
  // or thrown exception so failure paths leave state intact. A committed
  // top-level transaction emits one DALI_TRACE state_write_ok (target=tx).
  bool RunInTransaction(const TxFn& fn);

  bool SetValue(const std::string& key, const std::string& value);
  std::optional<std::string> GetValue(const std::string& key) const;
  bool DeleteValue(const std::string& key);

  // Monotonic generation counter incremented on every committed mutation.
  uint64_t Generation() const;
  bool BumpGeneration();

  sqlite3* Handle() const { return db_; }

 private:
  bool InitSchema();
  bool BumpGenerationLocked();
  // trace_commit=false lets SetValue/DeleteValue emit their own keyed event.
  bool RunTransaction(const TxFn& fn, bool trace_commit);

  sqlite3* db_ = nullptr;
  std::string db_path_;
  mutable std::string last_error_;
  int tx_depth_ = 0;
};

// Watches a StateStore directory via Linux inotify (with a clean stop pipe)
// so UI apps react promptly when a Service app or Plugin mutates SQLite WAL.
class StateWatcher {
 public:
  using ChangeCallback = std::function<void()>;

  StateWatcher();
  ~StateWatcher();

  StateWatcher(const StateWatcher&) = delete;
  StateWatcher& operator=(const StateWatcher&) = delete;

  bool Start(const std::string& db_path, ChangeCallback on_change);
  void Stop();
  bool IsRunning() const { return running_.load(); }

 private:
  void RunLoop(std::string dir_path, std::string base_name,
               ChangeCallback on_change);

  int inotify_fd_ = -1;
  int watch_fd_ = -1;
  int stop_pipe_[2] = {-1, -1};
  std::atomic<bool> running_{false};
  std::thread thread_;
};

}  // namespace action_common
