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

// SQLite WAL-mode key-value + domain-table store in the package data directory,
// shared by the <ui-application> and the <service-application> of a TPK.
// Plugin libraries cannot open it: they run in the plugin launcher, outside the
// package sandbox, and reach the state through the plugin bridge of the
// service.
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
  // or any thrown exception so failure paths leave state intact. A committed
  // top-level transaction emits one DALI_TRACE state_write_ok (target=tx).
  bool RunInTransaction(const TxFn& fn);

  bool SetValue(const std::string& key, const std::string& value);
  std::optional<std::string> GetValue(const std::string& key) const;
  bool DeleteValue(const std::string& key);

  enum class ReadStatus { kOk, kNotFound, kError };

  // Like GetValue()/Generation(), but tell a missing row from a failed read.
  // On kError, LastError() holds the reason and the output is unchanged.
  ReadStatus ReadValue(const std::string& key, std::string* value) const;
  ReadStatus ReadGeneration(uint64_t* generation) const;

  // Monotonic generation counter incremented on every committed mutation.
  // 0 when it cannot be read; see ReadGeneration().
  uint64_t Generation() const;
  bool BumpGeneration();
  // Generations this connection has committed since it was created.
  uint64_t LocalCommits() const { return local_commits_; }

  sqlite3* Handle() const { return db_; }

 private:
  bool InitSchema();
  bool BumpGenerationLocked();
  // Wakes the StateWatchers once a commit is visible to other connections. The
  // WAL write that wakes them first happens before that, so they may still have
  // read the old state.
  void NotifyCommitted() const;
  // Reads the first column of a one-row query with an optional ?1 key.
  ReadStatus ReadText(const char* sql, const std::string* key,
                      std::string* text) const;
  // trace_commit=false lets SetValue/DeleteValue emit their own keyed event.
  bool RunTransaction(const TxFn& fn, bool trace_commit);
  // Calls fn one level deeper; any exception becomes false + last_error_.
  bool RunContained(const TxFn& fn);

  sqlite3* db_ = nullptr;
  std::string db_path_;
  mutable std::string last_error_;
  int tx_depth_ = 0;
  uint64_t local_commits_ = 0;
  uint64_t pending_bumps_ = 0;  // Bumped in the open transaction.
};

// Tells commits made by other connections (service, TIDL worker) from those of
// the given store, so its owner does not react to its own writes. Use on the
// thread that owns the store.
class ExternalChangeDetector {
 public:
  explicit ExternalChangeDetector(const StateStore& store) : store_(store) {}

  // Takes the current state as already seen.
  void Reset();
  // True when another connection committed since the last Reset() or Poll().
  bool Poll();
  uint64_t Generation() const { return generation_; }

 private:
  const StateStore& store_;
  uint64_t generation_ = 0;
  uint64_t local_commits_ = 0;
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
  // False after Stop() and after the watch failed (evt=state_watch_err).
  bool IsRunning() const { return running_.load(); }

 private:
  void RunLoop(const std::string& base_name, const ChangeCallback& on_change);
  // Returns "" when stopped, otherwise the reason the watch cannot go on.
  std::string WatchUntilStopped(const std::string& base_name,
                                const ChangeCallback& on_change);
  void CloseFds();

  int inotify_fd_ = -1;
  int watch_fd_ = -1;
  int stop_pipe_[2] = {-1, -1};
  std::atomic<bool> running_{false};
  std::thread thread_;
};

}  // namespace action_common
