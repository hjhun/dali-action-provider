#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

#include "action_common/annotated_view_registry.h"
#include "action_common/state_store.h"
#include "action_common/trace_log.h"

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

TEST(TraceLogTest, FormatsSanitizesAndCapturesEvents) {
  struct Captured {
    TraceLevel level;
    std::string tag;
    std::string line;
  };
  std::vector<Captured> captured;
  SetTraceAppId("org.tizen.dali.testapp");
  SetTraceSink(
      [&](TraceLevel level, const std::string& tag, const std::string& line) {
        captured.push_back({level, tag, line});
      });

  EXPECT_EQ(SanitizeTraceValue("hello world\nnext"), "hello_world_next");
  EXPECT_EQ(SanitizeTraceValue(""), "-");
  EXPECT_EQ(
      FormatTraceLine("ui_click", "org.tizen.dali.settings", "Scan Now", "ok",
                      "k=v 1"),
      "evt=ui_click app=org.tizen.dali.settings target=Scan_Now status=ok "
      "detail=k=v_1");

  TraceUiClick("Scan");
  TraceUiSwitch("bt.buds", true);
  TraceUiCheckbox("rem.1", false);
  TraceUiTab("home.tab.live");
  TraceUiNav("settings.nav.bluetooth");
  TraceWarnErr("action_err", "View_FindById", "not_found=missing");
  TraceErr("state_write_err", "k", "db_closed");

  ASSERT_EQ(captured.size(), 7u);
  EXPECT_EQ(captured[0].tag, kTraceLogTag);
  EXPECT_EQ(captured[0].level, TraceLevel::kInfo);
  EXPECT_NE(captured[0].line.find("evt=ui_click"), std::string::npos);
  EXPECT_NE(captured[1].line.find("evt=ui_switch_toggled"), std::string::npos);
  EXPECT_NE(captured[1].line.find("selected=true"), std::string::npos);
  EXPECT_NE(captured[2].line.find("evt=ui_checkbox_toggled"),
            std::string::npos);
  EXPECT_NE(captured[2].line.find("checked=false"), std::string::npos);
  EXPECT_NE(captured[3].line.find("evt=ui_tab_selected"), std::string::npos);
  EXPECT_NE(captured[4].line.find("evt=ui_nav_selected"), std::string::npos);
  EXPECT_EQ(captured[5].level, TraceLevel::kWarn);
  EXPECT_NE(captured[5].line.find("evt=action_err"), std::string::npos);
  EXPECT_EQ(captured[6].level, TraceLevel::kError);
  EXPECT_NE(captured[6].line.find("evt=state_write_err"), std::string::npos);

  // Verify StateStore and AnnotatedViewRegistry emit structured events.
  captured.clear();
  AnnotatedViewRegistry reg;
  EXPECT_FALSE(reg.FindById("missing").success);
  ASSERT_EQ(captured.size(), 1u);
  EXPECT_NE(captured[0].line.find("evt=action_err"), std::string::npos);

  captured.clear();
  StateStore store;
  EXPECT_FALSE(store.SetValue("k", "v"));  // db closed -> state_write_err
  ASSERT_EQ(captured.size(), 1u);
  EXPECT_NE(captured[0].line.find("evt=state_write_err"), std::string::npos);

  ASSERT_TRUE(store.Open(":memory:"));
  EXPECT_TRUE(store.SetValue("k", "v"));
  ASSERT_EQ(captured.size(), 2u);
  EXPECT_NE(captured[1].line.find("evt=state_write_ok"), std::string::npos);

  ResetTraceSink();
}

}  // namespace
}  // namespace action_common
