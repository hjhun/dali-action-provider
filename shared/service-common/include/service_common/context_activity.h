#pragma once

#include <glib.h>

#include "service_common/idle_timer.h"

namespace service_common {

// Reports a worker thread as active whenever it is not waiting in its main
// context. Every request reaches a worker as a callback on that context, both
// for generated TIDL stubs and for the plugin bridge, so this covers them
// without a hook in each handler.
//
// Create and destroy it on the worker thread, inside a callback of the
// context. It wraps the poll function of the context, which has no user data,
// so a thread can have only one.
class ContextActivity {
 public:
  explicit ContextActivity(IdleTimer& timer);
  ~ContextActivity();

  ContextActivity(const ContextActivity&) = delete;
  ContextActivity& operator=(const ContextActivity&) = delete;

 private:
  static gint Poll(GPollFD* fds, guint count, gint timeout_ms);

  static thread_local ContextActivity* current_;

  IdleTimer::Activity initial_activity_;
  IdleTimer& timer_;
  GMainContext* const context_;
  const GPollFunc poll_;
};

}  // namespace service_common
