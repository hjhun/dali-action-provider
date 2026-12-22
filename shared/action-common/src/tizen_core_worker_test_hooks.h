#pragma once

// Points where a test can hold a thread of TizenCoreWorker to fix the order of
// events. Only a test that compiles the worker with ACTION_CORE_TEST_HOOKS has
// them, and defines them. They are called without the lock of the worker.
namespace action_common::test_hooks {

#ifdef ACTION_CORE_TEST_HOOKS
// InvokeSync() has queued its job and is about to wait for it.
void OnSyncJobQueued();
// InvokeSync() has found that its job was dropped, and has not handled it yet.
void OnSyncJobDropped();
// The helper thread of a destruction on the worker has released the worker.
void OnDeferredStopDone();
#else
inline void OnSyncJobQueued() {}
inline void OnSyncJobDropped() {}
inline void OnDeferredStopDone() {}
#endif

}  // namespace action_common::test_hooks
