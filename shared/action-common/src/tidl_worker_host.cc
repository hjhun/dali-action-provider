#include "action_common/tidl_worker_host.h"

#include <exception>
#include <utility>

#include "action_common/trace_log.h"

namespace action_common {

TidlWorkerHost::TidlWorkerHost(std::string task_name)
    : worker_(std::move(task_name)) {}

TidlWorkerHost::~TidlWorkerHost() { Stop(); }

bool TidlWorkerHost::Start(const std::string& db_path) {
  if (worker_.IsRunning()) return true;
  if (!worker_.Start()) return false;

  bool opened = false;
  std::string error;
  worker_.InvokeSync([&] {
    opened = store_.Open(db_path);
    if (!opened) error = store_.LastError();
  });
  if (!opened) {
    TraceErr("tidl_worker_err", worker_.Name(), "store_open=" + error);
    worker_.Stop();
    return false;
  }
  return true;
}

bool TidlWorkerHost::Install(const Installer& installer) {
  if (!installer) {
    TraceErr("tidl_worker_err", worker_.Name(), "null_installer");
    return false;
  }
  bool installed = false;
  const bool ran = worker_.InvokeSync([&] {
    Bindings bindings = installer(store_);
    if (bindings == nullptr) return;
    bindings_.push_back(std::move(bindings));
    installed = true;
  });
  if (!ran || !installed) {
    TraceErr("tidl_worker_err", worker_.Name(),
             ran ? "installer_returned_null" : "installer_failed");
    return false;
  }
  TraceOk("tidl_stub_installed", worker_.Name(), "");
  return true;
}

void TidlWorkerHost::Stop() {
  if (!worker_.IsRunning()) return;
  const auto release = [this] {
    // Stubs disconnect their rpc-port sources from this thread's context.
    while (!bindings_.empty()) bindings_.pop_back();
    store_.Close();
  };
  // On the worker itself, Stop() is refused and leaves the join to a helper.
  if (worker_.IsCurrentThread()) release();
  worker_.Stop(release);
}

}  // namespace action_common
