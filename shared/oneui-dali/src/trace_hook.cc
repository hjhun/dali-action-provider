#include "oneui_dali/trace_hook.h"

#include <mutex>

namespace oneui_dali {
namespace {

std::mutex& TraceMutex() {
  static std::mutex mu;
  return mu;
}

UiTraceCallback& TraceCallbackRef() {
  static UiTraceCallback cb;
  return cb;
}

}  // namespace

void SetUiTraceCallback(UiTraceCallback cb) {
  std::lock_guard<std::mutex> lock(TraceMutex());
  TraceCallbackRef() = std::move(cb);
}

void EmitUiTrace(const std::string& event, const std::string& target,
                 const std::string& status, const std::string& detail) {
  UiTraceCallback cb;
  {
    std::lock_guard<std::mutex> lock(TraceMutex());
    cb = TraceCallbackRef();
  }
  if (cb) {
    cb(event, target, status, detail);
  }
}

}  // namespace oneui_dali
