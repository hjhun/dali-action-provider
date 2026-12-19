#pragma once

#include <functional>
#include <string>

namespace oneui_dali {

// Optional lightweight trace sink hook so oneui-dali can emit structured UI
// events without taking a circular dependency on action-common or dlog.
using UiTraceCallback =
    std::function<void(const std::string& event, const std::string& target,
                       const std::string& status, const std::string& detail)>;

void SetUiTraceCallback(UiTraceCallback cb);

void EmitUiTrace(const std::string& event, const std::string& target,
                 const std::string& status = "ok",
                 const std::string& detail = {});

}  // namespace oneui_dali
