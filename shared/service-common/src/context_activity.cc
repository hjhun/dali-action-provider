#include "service_common/context_activity.h"

namespace service_common {

thread_local ContextActivity* ContextActivity::current_ = nullptr;

// initial_activity_ stands for the callback that creates this object, and
// ends when the one that destroys it does. Between them, Poll() suspends it.
ContextActivity::ContextActivity(IdleTimer& timer)
    : initial_activity_(timer),
      timer_(timer),
      context_(g_main_context_ref_thread_default()),
      poll_(g_main_context_get_poll_func(context_)) {
  current_ = this;
  g_main_context_set_poll_func(context_, Poll);
}

ContextActivity::~ContextActivity() {
  g_main_context_set_poll_func(context_, poll_);
  g_main_context_unref(context_);
  current_ = nullptr;
}

gint ContextActivity::Poll(GPollFD* fds, guint count, gint timeout_ms) {
  ContextActivity* self = current_;
  // A poll that does not wait, or one nested in a callback that is still
  // running, does not make the thread idle.
  if (timeout_ms == 0 || g_main_depth() > 0) {
    return self->poll_(fds, count, timeout_ms);
  }
  self->timer_.EndActivity();
  const gint ready = self->poll_(fds, count, timeout_ms);
  self->timer_.BeginActivity();
  return ready;
}

}  // namespace service_common
