#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

#include "action_common/annotated_view_registry.h"
#include "action_common/state_store.h"

namespace action_common {
namespace {

TEST(AnnotatedViewRegistryTest, RegisterFindFocusUnregister) {
  AnnotatedViewRegistry reg;
  EXPECT_EQ(reg.Size(), 0u);
  EXPECT_FALSE(reg.FindById("").success);
  EXPECT_FALSE(reg.FindById("missing").success);
  EXPECT_FALSE(reg.GetFocusedView().success);

  AnnotatedViewEntry empty;
  EXPECT_FALSE(reg.Register(empty));

  AnnotatedViewEntry a;
  a.id = "btn_scan";
  a.type = "Button";
  a.description = "Scan Bluetooth devices";
  a.annotation_name = "Scan";
  a.annotation_role = "button";
  a.window_bounds = {10, 20, 120, 48};
  a.is_focused = true;
  EXPECT_TRUE(reg.Register(a));

  AnnotatedViewEntry b;
  b.id = "sw_bt";
  b.type = "Switch";
  b.description = "Bluetooth toggle";
  b.is_focused = true;
  EXPECT_TRUE(reg.Register(b));

  // Registering b as focused clears focus on a.
  EXPECT_EQ(reg.Size(), 2u);
  const auto focused = reg.GetFocusedView();
  ASSERT_TRUE(focused.success);
  EXPECT_EQ(focused.view->id, "sw_bt");

  const auto found = reg.FindById("btn_scan");
  ASSERT_TRUE(found.success);
  EXPECT_FALSE(found.view->is_focused);
  EXPECT_EQ(found.view->annotation_name, "Scan");

  EXPECT_FALSE(reg.SetFocused("does_not_exist"));
  EXPECT_TRUE(reg.SetFocused("btn_scan"));
  EXPECT_EQ(reg.GetFocusedView().view->id, "btn_scan");

  EXPECT_TRUE(reg.SetFocused(""));
  EXPECT_FALSE(reg.GetFocusedView().success);

  EXPECT_FALSE(reg.Unregister("missing"));
  EXPECT_TRUE(reg.Unregister("sw_bt"));
  EXPECT_EQ(reg.Size(), 1u);
}

TEST(StateStoreTest, WalPersistenceAndRollback) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_state_store_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  {
    StateStore store;
    ASSERT_TRUE(store.Open(db));
    EXPECT_EQ(store.Generation(), 0u);
    EXPECT_TRUE(store.SetValue("bt.enabled", "true"));
    EXPECT_EQ(store.Generation(), 1u);
    EXPECT_EQ(store.GetValue("bt.enabled"), "true");
    EXPECT_FALSE(store.GetValue("missing").has_value());

    // Negative: failed transaction must roll back all mutations & generation.
    const bool tx_ok = store.RunInTransaction([](StateStore& s) {
      EXPECT_TRUE(
          s.Exec("INSERT INTO kv_store(key, value) VALUES ('temp', '1');"));
      return false;
    });
    EXPECT_FALSE(tx_ok);
    EXPECT_FALSE(store.GetValue("temp").has_value());
    EXPECT_EQ(store.Generation(), 1u);

    // Negative: empty key rejected.
    EXPECT_FALSE(store.SetValue("", "val"));
    store.Close();
  }

  // Reopen confirms persistence.
  StateStore reopened;
  ASSERT_TRUE(reopened.Open(db));
  EXPECT_EQ(reopened.GetValue("bt.enabled"), "true");
  EXPECT_EQ(reopened.Generation(), 1u);
  EXPECT_TRUE(reopened.DeleteValue("bt.enabled"));
  EXPECT_FALSE(reopened.GetValue("bt.enabled").has_value());

  std::filesystem::remove_all(dir);
}

TEST(StateWatcherTest, DetectsExternalWrite) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_action_state_watch_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  StateStore writer;
  ASSERT_TRUE(writer.Open(db));

  std::atomic<int> events{0};
  StateWatcher watcher;
  ASSERT_TRUE(watcher.Start(db, [&]() { events.fetch_add(1); }));

  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  ASSERT_TRUE(writer.SetValue("sync.key", "42"));

  for (int i = 0; i < 40 && events.load() == 0; ++i) {
    std::this_thread::sleep_for(std::chrono::milliseconds(25));
  }
  watcher.Stop();
  EXPECT_GT(events.load(), 0);
  std::filesystem::remove_all(dir);
}

}  // namespace
}  // namespace action_common
