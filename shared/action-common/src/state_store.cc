#include "action_common/state_store.h"
#include "action_common/trace_log.h"

#include <fcntl.h>
#include <poll.h>
#include <sqlite3.h>
#include <sys/inotify.h>
#include <unistd.h>

#include <cstring>
#include <filesystem>
#include <vector>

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
      tx_depth_(other.tx_depth_) {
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
    ++tx_depth_;
    bool ok = false;
    try {
      ok = fn(*this);
    } catch (const std::exception& e) {
      last_error_ = e.what();
      ok = false;
    }
    --tx_depth_;
    if (ok) {
      return Exec("RELEASE SAVEPOINT " + sp + ";");
    }
    Exec("ROLLBACK TO SAVEPOINT " + sp + ";");
    Exec("RELEASE SAVEPOINT " + sp + ";");
    return false;
  }

  if (!Exec("BEGIN IMMEDIATE;")) {
    return false;
  }
  ++tx_depth_;
  bool ok = false;
  try {
    ok = fn(*this);
    if (ok) {
      ok = BumpGenerationLocked();
    }
  } catch (const std::exception& e) {
    last_error_ = e.what();
    ok = false;
  }
  --tx_depth_;
  if (ok) {
    if (!Exec("COMMIT;")) {
      Exec("ROLLBACK;");
      return false;
    }
    if (trace_commit) {
      TraceOk("state_write_ok", "tx", "op=commit");
    }
    return true;
  }
  Exec("ROLLBACK;");
  return false;
}

bool StateStore::BumpGenerationLocked() {
  return Exec(
      "INSERT INTO schema_meta(key, value) VALUES ('generation', '1') "
      "ON CONFLICT(key) DO UPDATE SET "
      "value = CAST(CAST(value AS INTEGER) + 1 AS TEXT);");
}

bool StateStore::BumpGeneration() { return BumpGenerationLocked(); }

uint64_t StateStore::Generation() const {
  if (db_ == nullptr) {
    return 0;
  }
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(
          db_, "SELECT value FROM schema_meta WHERE key = 'generation';", -1,
          &stmt, nullptr) != SQLITE_OK) {
    return 0;
  }
  uint64_t gen = 0;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    const unsigned char* txt = sqlite3_column_text(stmt, 0);
    if (txt != nullptr) {
      gen = static_cast<uint64_t>(
          std::strtoull(reinterpret_cast<const char*>(txt), nullptr, 10));
    }
  }
  sqlite3_finalize(stmt);
  return gen;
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
        sqlite3_bind_text(stmt, 1, key.c_str(), static_cast<int>(key.size()),
                          SQLITE_TRANSIENT);
        sqlite3_bind_text(stmt, 2, value.c_str(),
                          static_cast<int>(value.size()), SQLITE_TRANSIENT);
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
  if (db_ == nullptr || key.empty()) {
    return std::nullopt;
  }
  sqlite3_stmt* stmt = nullptr;
  if (sqlite3_prepare_v2(db_, "SELECT value FROM kv_store WHERE key = ?1;", -1,
                         &stmt, nullptr) != SQLITE_OK) {
    return std::nullopt;
  }
  sqlite3_bind_text(stmt, 1, key.c_str(), static_cast<int>(key.size()),
                    SQLITE_TRANSIENT);
  std::optional<std::string> result;
  if (sqlite3_step(stmt) == SQLITE_ROW) {
    const unsigned char* txt = sqlite3_column_text(stmt, 0);
    const int len = sqlite3_column_bytes(stmt, 0);
    if (txt != nullptr && len >= 0) {
      result.emplace(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
    }
  }
  sqlite3_finalize(stmt);
  return result;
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
        sqlite3_bind_text(stmt, 1, key.c_str(), static_cast<int>(key.size()),
                          SQLITE_TRANSIENT);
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

  if (pipe(stop_pipe_) != 0) {
    stop_pipe_[0] = stop_pipe_[1] = -1;
    return false;
  }
  inotify_fd_ = inotify_init1(IN_NONBLOCK | IN_CLOEXEC);
  if (inotify_fd_ < 0) {
    close(stop_pipe_[0]);
    close(stop_pipe_[1]);
    stop_pipe_[0] = stop_pipe_[1] = -1;
    return false;
  }
  watch_fd_ =
      inotify_add_watch(inotify_fd_, dir_path.c_str(),
                        IN_CLOSE_WRITE | IN_MODIFY | IN_MOVED_TO | IN_CREATE);
  if (watch_fd_ < 0) {
    close(inotify_fd_);
    close(stop_pipe_[0]);
    close(stop_pipe_[1]);
    inotify_fd_ = -1;
    stop_pipe_[0] = stop_pipe_[1] = -1;
    return false;
  }

  running_.store(true);
  thread_ = std::thread(&StateWatcher::RunLoop, this, dir_path,
                        p.filename().string(), std::move(on_change));
  return true;
}

void StateWatcher::Stop() {
  if (!running_.exchange(false)) {
    return;
  }
  if (stop_pipe_[1] >= 0) {
    const char byte = 1;
    const ssize_t ignored = write(stop_pipe_[1], &byte, 1);
    (void)ignored;
  }
  if (thread_.joinable()) {
    thread_.join();
  }
  if (watch_fd_ >= 0 && inotify_fd_ >= 0) {
    inotify_rm_watch(inotify_fd_, watch_fd_);
    watch_fd_ = -1;
  }
  if (inotify_fd_ >= 0) {
    close(inotify_fd_);
    inotify_fd_ = -1;
  }
  if (stop_pipe_[0] >= 0) {
    close(stop_pipe_[0]);
    stop_pipe_[0] = -1;
  }
  if (stop_pipe_[1] >= 0) {
    close(stop_pipe_[1]);
    stop_pipe_[1] = -1;
  }
}

void StateWatcher::RunLoop(std::string /*dir_path*/, std::string base_name,
                           ChangeCallback on_change) {
  const std::string wal_name = base_name + "-wal";
  struct pollfd fds[2];
  fds[0].fd = inotify_fd_;
  fds[0].events = POLLIN;
  fds[1].fd = stop_pipe_[0];
  fds[1].events = POLLIN;

  std::vector<char> buf(4096);
  while (running_.load()) {
    // Event-driven: the stop pipe wakes this poll, so no timeout is needed.
    const int pr = poll(fds, 2, -1);
    if (pr < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (fds[1].revents & POLLIN) {
      break;
    }
    if (!(fds[0].revents & POLLIN)) {
      continue;
    }
    bool relevant = false;
    for (;;) {
      const ssize_t len = read(inotify_fd_, buf.data(), buf.size());
      if (len <= 0) {
        break;
      }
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
    if (relevant && on_change) {
      on_change();
    }
  }
}

}  // namespace action_common
