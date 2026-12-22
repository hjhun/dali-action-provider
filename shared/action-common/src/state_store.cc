#include "action_common/state_store.h"

#include <fcntl.h>
#include <poll.h>
#include <sqlite3.h>
#if defined(__GNUC__) || defined(__clang__)
// Turn ignored sqlite3_bind_text() results in this TU into compile errors.
extern "C" SQLITE_API int sqlite3_bind_text(sqlite3_stmt*, int, const char*,
                                            int, void (*)(void*))
    __attribute__((warn_unused_result));
#endif
#include <sys/inotify.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdlib>
#include <filesystem>
#include <vector>

#include "action_common/trace_log.h"

namespace action_common {
namespace {

constexpr const char kInitSql[] = R"(
CREATE TABLE IF NOT EXISTS schema_meta (
  key   TEXT PRIMARY KEY,
  value TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS kv_store (
  key        TEXT PRIMARY KEY,
  value      TEXT NOT NULL,
  updated_at INTEGER NOT NULL DEFAULT (strftime('%s', 'now'))
);
INSERT OR IGNORE INTO schema_meta(key, value) VALUES ('generation', '0');
INSERT OR IGNORE INTO schema_meta(key, value) VALUES ('schema_version', '1');
)";

}  // namespace

StateStore::StateStore() = default;

StateStore::~StateStore() { Close(); }

StateStore::StateStore(StateStore&& other) noexcept
    : db_(other.db_),
      db_path_(std::move(other.db_path_)),
      last_error_(std::move(other.last_error_)),
      tx_depth_(other.tx_depth_),
      local_commits_(other.local_commits_),
      pending_bumps_(other.pending_bumps_) {
  other.db_ = nullptr;
  other.tx_depth_ = 0;
}

StateStore& StateStore::operator=(StateStore&& other) noexcept {
  if (this != &other) {
    Close();
    db_ = other.db_;
    db_path_ = std::move(other.db_path_);
    last_error_ = std::move(other.last_error_);
    tx_depth_ = other.tx_depth_;
    local_commits_ = other.local_commits_;
    pending_bumps_ = other.pending_bumps_;
    other.db_ = nullptr;
    other.tx_depth_ = 0;
  }
  return *this;
}

bool StateStore::Open(const std::string& db_path) {
  Close();
  if (db_path.empty()) {
    last_error_ = "Empty database path";
    return false;
  }

  if (db_path != ":memory:") {
    std::error_code ec;
    const auto parent = std::filesystem::path(db_path).parent_path();
    if (!parent.empty()) {
      std::filesystem::create_directories(parent, ec);
    }
  }

  const int flags =
      SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
  sqlite3* raw = nullptr;
  const int rc = sqlite3_open_v2(db_path.c_str(), &raw, flags, nullptr);
  if (rc != SQLITE_OK || raw == nullptr) {
    last_error_ = raw ? sqlite3_errmsg(raw) : "sqlite3_open_v2 failed";
    if (raw != nullptr) {
      sqlite3_close(raw);
    }
    return false;
  }

  db_ = raw;
  db_path_ = db_path;
  sqlite3_busy_timeout(db_, 5000);

  if (!Exec("PRAGMA journal_mode=WAL;") ||
      !Exec("PRAGMA synchronous=NORMAL;") || !Exec("PRAGMA foreign_keys=ON;") ||
      !InitSchema()) {
    Close();
    return false;
  }
  return true;
}

void StateStore::Close() {
  if (db_ != nullptr) {
    sqlite3_close(db_);
    db_ = nullptr;
  }
  tx_depth_ = 0;
  pending_bumps_ = 0;
}

bool StateStore::IsOpen() const { return db_ != nullptr; }

bool StateStore::Exec(const std::string& sql) {
  if (db_ == nullptr) {
    last_error_ = "Database is not open";
    return false;
  }
  char* err = nullptr;
  const int rc = sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &err);
  if (rc != SQLITE_OK) {
    last_error_ = err ? err : sqlite3_errmsg(db_);
    if (err != nullptr) {
      sqlite3_free(err);
    }
    return false;
  }
  return true;
}

bool StateStore::InitSchema() { return Exec(kInitSql); }

bool StateStore::RunInTransaction(const TxFn& fn) {
  return RunTransaction(fn, true);
}

bool StateStore::RunContained(const TxFn& fn) {
  bool ok = false;
  ++tx_depth_;
  try {
    ok = fn(*this);
  } catch (const std::exception& e) {
    last_error_ = e.what();
  } catch (...) {
    last_error_ = "Unknown exception in transaction";
  }
  --tx_depth_;
  return ok;
}

bool StateStore::RunTransaction(const TxFn& fn, bool trace_commit) {
  if (db_ == nullptr || !fn) {
    last_error_ = db_ == nullptr ? "Database is not open" : "Null tx callback";
    return false;
  }
  if (tx_depth_ > 0) {
    const std::string sp = "sp_" + std::to_string(tx_depth_);
    if (!Exec("SAVEPOINT " + sp + ";")) {
      return false;
    }
    const uint64_t outer_bumps = pending_bumps_;
    if (RunContained(fn)) {
      return Exec("RELEASE SAVEPOINT " + sp + ";");
    }
    pending_bumps_ = outer_bumps;
    Exec("ROLLBACK TO SAVEPOINT " + sp + ";");
    Exec("RELEASE SAVEPOINT " + sp + ";");
    return false;
  }

  if (!Exec("BEGIN IMMEDIATE;")) {
    return false;
  }
  pending_bumps_ = 0;
  if (!RunContained(fn) || !BumpGenerationLocked() || !Exec("COMMIT;")) {
    pending_bumps_ = 0;
    // Keep the original failure: a later ROLLBACK error would hide it.
    const std::string error = last_error_;
    Exec("ROLLBACK;");
    last_error_ = error;
    return false;
  }
  local_commits_ += pending_bumps_;
  pending_bumps_ = 0;
  NotifyCommitted();
  if (trace_commit) {
    TraceOk("state_write_ok", "tx", "op=commit");
  }
  return true;
}

bool StateStore::BumpGenerationLocked() {
  const bool ok = Exec(
      "INSERT INTO schema_meta(key, value) VALUES ('generation', '1') "
      "ON CONFLICT(key) DO UPDATE SET "
      "value = CAST(CAST(value AS INTEGER) + 1 AS TEXT);");
  if (ok) ++pending_bumps_;
  return ok;
}

bool StateStore::BumpGeneration() {
  const bool ok = BumpGenerationLocked();
  if (tx_depth_ == 0) {  // Auto-committed.
    local_commits_ += pending_bumps_;
    pending_bumps_ = 0;
    if (ok) NotifyCommitted();
  }
  return ok;
}

void StateStore::NotifyCommitted() const {
  if (db_path_ == ":memory:") return;
  // Touches the timestamps only; StateWatcher gets IN_ATTRIB.
  if (utimensat(AT_FDCWD, db_path_.c_str(), nullptr, 0) != 0) {
    TraceErr("state_notify_err", "state.db",
             "utimensat_errno=" + std::to_string(errno));
  }
}

StateStore::ReadStatus StateStore::ReadText(const char* sql,
                                            const std::string* key,
                                            std::string* text) const {
  if (db_ == nullptr) {
    last_error_ = "Database is not open";
    return ReadStatus::kError;
  }
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
    last_error_ = sqlite3_errmsg(db_);
    return ReadStatus::kError;
  }
  // An unbound key would be NULL, which matches no row.
  if (key != nullptr &&
      sqlite3_bind_text(stmt, 1, key->c_str(), static_cast<int>(key->size()),
                        SQLITE_TRANSIENT) != SQLITE_OK) {
    last_error_ = sqlite3_errmsg(db_);
    sqlite3_finalize(stmt);
    return ReadStatus::kError;
  }
  ReadStatus status = ReadStatus::kNotFound;
  const int rc = sqlite3_step(stmt);
  if (rc == SQLITE_ROW) {
    const unsigned char* raw = sqlite3_column_text(stmt, 0);
    const int size = sqlite3_column_bytes(stmt, 0);
    if (raw != nullptr) {
      text->assign(reinterpret_cast<const char*>(raw),
                   static_cast<size_t>(size));
      status = ReadStatus::kOk;
    }
  } else if (rc != SQLITE_DONE) {
    last_error_ = sqlite3_errmsg(db_);
    status = ReadStatus::kError;
  }
  sqlite3_finalize(stmt);
  return status;
}

StateStore::ReadStatus StateStore::ReadValue(const std::string& key,
                                             std::string* value) const {
  if (key.empty()) {
    last_error_ = "Empty key";
    return ReadStatus::kError;
  }
  return ReadText("SELECT value FROM kv_store WHERE key = ?1;", &key, value);
}

StateStore::ReadStatus StateStore::ReadGeneration(uint64_t* generation) const {
  std::string text;
  const ReadStatus status =
      ReadText("SELECT value FROM schema_meta WHERE key = 'generation';",
               nullptr, &text);
  if (status == ReadStatus::kOk) {
    *generation = std::strtoull(text.c_str(), nullptr, 10);
  }
  return status;
}

uint64_t StateStore::Generation() const {
  uint64_t generation = 0;
  ReadGeneration(&generation);
  return generation;
}

bool StateStore::SetValue(const std::string& key, const std::string& value) {
  if (db_ == nullptr || key.empty()) {
    last_error_ = db_ == nullptr ? "Database is not open" : "Empty key";
    TraceErr("state_write_err", key.empty() ? "-" : key, last_error_);
    return false;
  }
  const bool ok = RunTransaction(
      [&](StateStore& s) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(
                s.db_,
                "INSERT INTO kv_store(key, value, updated_at) "
                "VALUES (?1, ?2, strftime('%s', 'now')) "
                "ON CONFLICT(key) DO UPDATE SET "
                "value = excluded.value, updated_at = excluded.updated_at;",
                -1, &stmt, nullptr) != SQLITE_OK) {
          s.last_error_ = sqlite3_errmsg(s.db_);
          return false;
        }
        if (sqlite3_bind_text(stmt, 1, key.c_str(),
                              static_cast<int>(key.size()),
                              SQLITE_TRANSIENT) != SQLITE_OK ||
            sqlite3_bind_text(stmt, 2, value.c_str(),
                              static_cast<int>(value.size()),
                              SQLITE_TRANSIENT) != SQLITE_OK) {
          s.last_error_ = sqlite3_errmsg(s.db_);
          sqlite3_finalize(stmt);
          return false;
        }
        const int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
          s.last_error_ = sqlite3_errmsg(s.db_);
          return false;
        }
        return true;
      },
      /*trace_commit=*/false);
  if (ok) {
    TraceOk("state_write_ok", key, "len=" + std::to_string(value.size()));
  } else {
    TraceErr("state_write_err", key, last_error_);
  }
  return ok;
}

std::optional<std::string> StateStore::GetValue(const std::string& key) const {
  std::string value;
  if (ReadValue(key, &value) != ReadStatus::kOk) return std::nullopt;
  return value;
}

bool StateStore::DeleteValue(const std::string& key) {
  if (db_ == nullptr || key.empty()) {
    last_error_ = db_ == nullptr ? "Database is not open" : "Empty key";
    TraceErr("state_write_err", key.empty() ? "-" : key, last_error_);
    return false;
  }
  const bool ok = RunTransaction(
      [&](StateStore& s) {
        sqlite3_stmt* stmt = nullptr;
        if (sqlite3_prepare_v2(s.db_, "DELETE FROM kv_store WHERE key = ?1;",
                               -1, &stmt, nullptr) != SQLITE_OK) {
          s.last_error_ = sqlite3_errmsg(s.db_);
          return false;
        }
        if (sqlite3_bind_text(stmt, 1, key.c_str(),
                              static_cast<int>(key.size()),
                              SQLITE_TRANSIENT) != SQLITE_OK) {
          s.last_error_ = sqlite3_errmsg(s.db_);
          sqlite3_finalize(stmt);
          return false;
        }
        const int rc = sqlite3_step(stmt);
        sqlite3_finalize(stmt);
        if (rc != SQLITE_DONE) {
          s.last_error_ = sqlite3_errmsg(s.db_);
          return false;
        }
        return true;
      },
      /*trace_commit=*/false);
  if (ok) {
    TraceOk("state_write_ok", key, "op=delete");
  } else {
    TraceErr("state_write_err", key, last_error_);
  }
  return ok;
}

// --- ExternalChangeDetector ---

void ExternalChangeDetector::Reset() {
  store_.ReadGeneration(&generation_);
  local_commits_ = store_.LocalCommits();
}

bool ExternalChangeDetector::Poll() {
  uint64_t current = 0;
  if (store_.ReadGeneration(&current) != StateStore::ReadStatus::kOk) {
    TraceErr("state_reload_err", "state.db", store_.LastError());
    return false;
  }
  const uint64_t local = store_.LocalCommits();
  const bool external = current - generation_ != local - local_commits_;
  generation_ = current;
  local_commits_ = local;
  return external;
}

// --- StateWatcher ---

StateWatcher::StateWatcher() = default;

StateWatcher::~StateWatcher() { Stop(); }

bool StateWatcher::Start(const std::string& db_path, ChangeCallback on_change) {
  Stop();
  if (db_path.empty() || db_path == ":memory:" || !on_change) {
    return false;
  }
  std::filesystem::path p(db_path);
  std::error_code ec;
  const std::string dir_path =
      p.parent_path().empty() ? std::string(".") : p.parent_path().string();
  std::filesystem::create_directories(dir_path, ec);

  if (pipe2(stop_pipe_, O_CLOEXEC) != 0) {
    stop_pipe_[0] = stop_pipe_[1] = -1;
    return false;
  }
  inotify_fd_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if (inotify_fd_ < 0) {
    CloseFds();
    return false;
  }
  watch_fd_ = inotify_add_watch(
      inotify_fd_, dir_path.c_str(),
      IN_CLOSE_WRITE | IN_MODIFY | IN_MOVED_TO | IN_CREATE | IN_ATTRIB);
  if (watch_fd_ < 0) {
    CloseFds();
    return false;
  }

  running_.store(true);
  thread_ = std::thread(
      [this, base_name = p.filename().string(),
       on_change = std::move(on_change)] { RunLoop(base_name, on_change); });
  return true;
}

void StateWatcher::Stop() {
  // The thread may have ended by itself after a failure; it is joined anyway.
  running_.store(false);
  if (!thread_.joinable()) return;
  const char byte = 1;
  const ssize_t ignored = write(stop_pipe_[1], &byte, 1);
  (void)ignored;
  thread_.join();
  CloseFds();
}

void StateWatcher::CloseFds() {
  // Closing the inotify descriptor also removes its watch.
  watch_fd_ = -1;
  for (int* fd : {&inotify_fd_, &stop_pipe_[0], &stop_pipe_[1]}) {
    if (*fd >= 0) close(*fd);
    *fd = -1;
  }
}

void StateWatcher::RunLoop(const std::string& base_name,
                           const ChangeCallback& on_change) {
  const std::string error = WatchUntilStopped(base_name, on_change);
  if (error.empty()) return;
  TraceErr("state_watch_err", base_name, error);
  running_.store(false);
}

std::string StateWatcher::WatchUntilStopped(const std::string& base_name,
                                            const ChangeCallback& on_change) {
  const std::string wal_name = base_name + "-wal";
  struct pollfd fds[2];
  fds[0].fd = inotify_fd_;
  fds[0].events = POLLIN;
  fds[1].fd = stop_pipe_[0];
  fds[1].events = POLLIN;

  std::vector<char> buf(4096);
  while (running_.load()) {
    // Event-driven: the stop pipe wakes this poll, so no timeout is needed.
    if (poll(fds, 2, -1) < 0) {
      if (errno == EINTR) continue;
      return "poll_errno=" + std::to_string(errno);
    }
    if (fds[1].revents != 0) break;
    if (!(fds[0].revents & POLLIN)) {
      return "poll_revents=" + std::to_string(fds[0].revents);
    }
    bool relevant = false;
    for (;;) {
      const ssize_t len = read(inotify_fd_, buf.data(), buf.size());
      if (len < 0 && errno == EINTR) continue;
      if (len < 0 && errno != EAGAIN) {
        return "read_errno=" + std::to_string(errno);
      }
      if (len <= 0) break;
      ssize_t offset = 0;
      while (offset < len) {
        const auto* ev =
            reinterpret_cast<const struct inotify_event*>(buf.data() + offset);
        if (ev->len > 0) {
          const std::string name(ev->name);
          if (name == base_name || name == wal_name) {
            relevant = true;
          }
        }
        offset += static_cast<ssize_t>(sizeof(struct inotify_event) + ev->len);
      }
    }
    if (relevant) on_change();
  }
  return {};
}

}  // namespace action_common
