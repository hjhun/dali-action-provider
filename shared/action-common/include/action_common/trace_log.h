#pragma once

#include <functional>
#include <string>
#include <string_view>

namespace action_common {

// Canonical dlog tag for structured behavior and fault verification across the
// DALi One UI Action Provider SDK, services, plugins, and all 21 UI apps.
constexpr const char* kTraceLogTag = "DALI_TRACE";

enum class TraceLevel {
  kInfo,
  kWarn,
  kError,
};

using TraceSink = std::function<void(TraceLevel level, const std::string& tag,
                                     const std::string& line)>;

// Configure the process-wide default package/app id emitted in `app=<id>`.
void SetTraceAppId(std::string app_id);
std::string GetTraceAppId();

// Override the trace output sink (e.g., for deterministic GTest capture).
// Pass nullptr or call ResetTraceSink() to restore the default dlog sink.
void SetTraceSink(TraceSink sink);
void ResetTraceSink();

// Replace whitespace/control characters so each emitted line stays strictly
// single-line and machine-parseable (`evt=... app=... target=... status=...`).
std::string SanitizeTraceValue(std::string_view raw,
                               std::string_view fallback = "-");

// Format a structured trace payload:
// `evt=<event> app=<pkgid> target=<widget_or_action> status=<ok|err>
// detail=<kv>`
std::string FormatTraceLine(std::string_view event, std::string_view app_id,
                            std::string_view target, std::string_view status,
                            std::string_view detail = {});

// Emit a structured trace event. Expected negative-input rejections such as
// `action_err` default to WARN level unless TraceLevel::kError is requested.
void TraceEvent(std::string_view event, std::string_view target,
                std::string_view status = "ok", std::string_view detail = {},
                TraceLevel level = TraceLevel::kInfo,
                std::string_view app_id_override = {});

inline void TraceOk(std::string_view event, std::string_view target,
                    std::string_view detail = {},
                    std::string_view app_id_override = {}) {
  TraceEvent(event, target, "ok", detail, TraceLevel::kInfo, app_id_override);
}

inline void TraceWarnErr(std::string_view event, std::string_view target,
                         std::string_view detail = {},
                         std::string_view app_id_override = {}) {
  TraceEvent(event, target, "err", detail, TraceLevel::kWarn, app_id_override);
}

inline void TraceErr(std::string_view event, std::string_view target,
                     std::string_view detail = {},
                     std::string_view app_id_override = {}) {
  TraceEvent(event, target, "err", detail, TraceLevel::kError, app_id_override);
}

// Convenience helpers for uniform UI interaction events across all 21 apps.
inline void TraceUiClick(std::string_view target,
                         std::string_view detail = {}) {
  TraceOk("ui_click", target, detail);
}

inline void TraceUiSwitch(std::string_view target, bool selected,
                          std::string_view detail = {}) {
  std::string d = selected ? "selected=true" : "selected=false";
  if (!detail.empty()) {
    d.push_back(',');
    d.append(detail);
  }
  TraceOk("ui_switch_toggled", target, d);
}

inline void TraceUiCheckbox(std::string_view target, bool checked,
                            std::string_view detail = {}) {
  std::string d = checked ? "checked=true" : "checked=false";
  if (!detail.empty()) {
    d.push_back(',');
    d.append(detail);
  }
  TraceOk("ui_checkbox_toggled", target, d);
}

inline void TraceUiTab(std::string_view target, std::string_view detail = {}) {
  TraceOk("ui_tab_selected", target, detail);
}

inline void TraceUiNav(std::string_view target, std::string_view detail = {}) {
  TraceOk("ui_nav_selected", target, detail);
}

}  // namespace action_common
