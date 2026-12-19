#include "action_common/trace_log.h"

#include <mutex>

#ifdef ACTION_COMMON_WITH_DALI
#include <dlog.h>
#endif

namespace action_common {
namespace {

struct TraceState {
  std::mutex mutex;
  std::string app_id = "unknown";
  TraceSink sink;
};

TraceState& State() {
  static TraceState state;
  return state;
}

bool IsUnsignedAsciiSafe(unsigned char c) { return c > 0x20 && c < 0x7F; }

}  // namespace

void SetTraceAppId(std::string app_id) {
  std::lock_guard<std::mutex> lock(State().mutex);
  State().app_id = app_id.empty() ? "unknown" : SanitizeTraceValue(app_id);
}

std::string GetTraceAppId() {
  std::lock_guard<std::mutex> lock(State().mutex);
  return State().app_id;
}

void SetTraceSink(TraceSink sink) {
  std::lock_guard<std::mutex> lock(State().mutex);
  State().sink = std::move(sink);
}

void ResetTraceSink() {
  std::lock_guard<std::mutex> lock(State().mutex);
  State().sink = nullptr;
}

std::string SanitizeTraceValue(std::string_view raw,
                               std::string_view fallback) {
  if (raw.empty()) {
    return std::string(fallback);
  }
  std::string out;
  out.reserve(raw.size());
  for (unsigned char c : raw) {
    if (IsUnsignedAsciiSafe(c)) {
      out.push_back(static_cast<char>(c));
    } else if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      if (out.empty() || out.back() != '_') {
        out.push_back('_');
      }
    } else if (c >= 0x80) {
      // Preserve UTF-8 multibyte text (e.g., localized labels/messages).
      out.push_back(static_cast<char>(c));
    } else {
      out.push_back('_');
    }
  }
  while (!out.empty() && out.back() == '_') {
    out.pop_back();
  }
  return out.empty() ? std::string(fallback) : out;
}

std::string FormatTraceLine(std::string_view event, std::string_view app_id,
                            std::string_view target, std::string_view status,
                            std::string_view detail) {
  std::string line;
  line.reserve(64 + event.size() + app_id.size() + target.size() +
               status.size() + detail.size());
  line.append("evt=");
  line.append(SanitizeTraceValue(event, "unknown"));
  line.append(" app=");
  line.append(SanitizeTraceValue(app_id, "unknown"));
  line.append(" target=");
  line.append(SanitizeTraceValue(target, "-"));
  line.append(" status=");
  line.append(SanitizeTraceValue(status, "ok"));
  line.append(" detail=");
  line.append(SanitizeTraceValue(detail, "-"));
  return line;
}

void TraceEvent(std::string_view event, std::string_view target,
                std::string_view status, std::string_view detail,
                TraceLevel level, std::string_view app_id_override) {
  TraceSink sink;
  std::string app_id;
  {
    auto& st = State();
    std::lock_guard<std::mutex> lock(st.mutex);
    sink = st.sink;
#ifndef ACTION_COMMON_WITH_DALI
    if (!sink) {
      return;
    }
#endif
    app_id = app_id_override.empty() ? st.app_id : std::string(app_id_override);
  }

  const std::string line =
      FormatTraceLine(event, app_id, target, status, detail);
  if (sink) {
    sink(level, kTraceLogTag, line);
    return;
  }
#ifdef ACTION_COMMON_WITH_DALI
  log_priority prio = DLOG_INFO;
  if (level == TraceLevel::kWarn) {
    prio = DLOG_WARN;
  } else if (level == TraceLevel::kError) {
    prio = DLOG_ERROR;
  }
  dlog_print(prio, kTraceLogTag, "%s", line.c_str());
#endif
}

}  // namespace action_common
