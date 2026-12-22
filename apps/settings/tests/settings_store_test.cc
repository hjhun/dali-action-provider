#include <gtest/gtest.h>
#include <json/json.h>
#include <sqlite3.h>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <sstream>
#include <string>
#include <thread>

#include "settings_store.h"

namespace settings_domain {
namespace {

TEST(SettingsDomainStoreTest, SeedBluetoothAndSettingsCrud) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_settings_domain_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open(db));
  SettingsDomainStore domain(raw);
  ASSERT_TRUE(domain.EnsureSeeded());

  const auto paired = domain.GetPairedDevices(false);
  EXPECT_EQ(paired.size(), 3u);
  const auto speakers = domain.GetPairedDevices(true);
  EXPECT_EQ(speakers.size(), 2u);

  // Connect & verify speaker output sync.
  EXPECT_TRUE(domain.ConnectDevice("AA:BB:CC:DD:EE:01", "replace").success);
  EXPECT_EQ(domain.GetConnectedSpeakers().size(), 1u);
  EXPECT_EQ(domain.ActiveSoundOutput(), "Samsung Soundbar Q990");

  // Negative: connect missing device.
  EXPECT_FALSE(domain.ConnectDevice("FF:FF:FF:FF:FF:FF").success);
  EXPECT_FALSE(domain.DisconnectDevice("FF:FF:FF:FF:FF:FF").success);
  EXPECT_FALSE(domain.UnpairDevice("").success);

  // Disconnect reverts output to TV Speaker.
  EXPECT_TRUE(domain.DisconnectDevice("AA:BB:CC:DD:EE:01").success);
  EXPECT_EQ(domain.GetConnectedSpeakers().size(), 0u);
  EXPECT_EQ(domain.ActiveSoundOutput(), "TV Speaker");

  // Connect last speaker reconnects soundbar.
  EXPECT_TRUE(domain.ConnectLastSpeakers().success);
  EXPECT_EQ(domain.GetConnectedSpeakers().size(), 1u);

  // Scan discovers portable speaker.
  EXPECT_GE(domain.ScanDevices().size(), 4u);

  // Settings Search/Get/Set + negative range check.
  EXPECT_FALSE(domain.SearchItems("bright").empty());
  EXPECT_TRUE(domain.SetItemValue("picture.brightness", "75").success);
  EXPECT_EQ(domain.GetItem("picture.brightness")->value, "75");
  EXPECT_FALSE(domain.SetItemValue("picture.brightness", "999").success);
  EXPECT_EQ(domain.GetItem("picture.brightness")->value, "75");
  EXPECT_FALSE(domain.SetItemValue("missing.item", "1").success);

  // Magnification zoom bounds.
  EXPECT_TRUE(domain.SetMagnificationZoom(200).success);
  EXPECT_EQ(domain.GetMagnificationZoom(), 200);
  EXPECT_TRUE(domain.IsMagnificationEnabled());
  EXPECT_FALSE(domain.SetMagnificationZoom(999).success);
  EXPECT_EQ(domain.GetMagnificationZoom(), 200);

  // Wi-Fi & Q-Symphony.
  std::string out_name;
  EXPECT_TRUE(domain.ConnectWifiSpeaker(1, out_name).success);
  EXPECT_EQ(out_name, "Living Room Wi-Fi Speaker");
  EXPECT_FALSE(domain.ConnectWifiSpeaker(99, out_name).success);
  EXPECT_TRUE(domain.ConnectQSymphony().success);
  EXPECT_EQ(domain.ActiveSoundOutput(), "Q-Symphony");
  EXPECT_TRUE(domain.DisconnectQSymphony(out_name).success);
  EXPECT_EQ(out_name, "TV Speaker");

  // Unpair removes device.
  EXPECT_TRUE(domain.UnpairDevice("AA:BB:CC:DD:EE:03").success);
  EXPECT_FALSE(domain.FindDevice("AA:BB:CC:DD:EE:03").has_value());

  std::filesystem::remove_all(dir);
}

// Calls hook before the connection runs a statement that contains text.
struct StatementHook {
  std::string text;
  std::function<void()> hook;

  void Attach(sqlite3* db) {
    sqlite3_trace_v2(
        db, SQLITE_TRACE_STMT,
        [](unsigned, void* self, void* statement, void*) {
          auto* hook = static_cast<StatementHook*>(self);
          const char* sql = sqlite3_sql(static_cast<sqlite3_stmt*>(statement));
          if (std::string(sql).find(hook->text) != std::string::npos) {
            hook->hook();
          }
          return 0;
        },
        this);
  }
};

// The TIDL and the bridge worker each use their own connection.
TEST(SettingsDomainStoreTest, DisconnectDoesNotUndoAConcurrentConnect) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_settings_race_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();
  action_common::StateStore tidl;
  action_common::StateStore bridge;
  ASSERT_TRUE(tidl.Open(db));
  ASSERT_TRUE(bridge.Open(db));
  SettingsDomainStore tidl_domain(tidl);
  SettingsDomainStore bridge_domain(bridge);
  ASSERT_TRUE(tidl_domain.EnsureSeeded());
  ASSERT_TRUE(tidl_domain.ConnectDevice("AA:BB:CC:DD:EE:01").success);

  std::atomic<bool> blocked{false};
  std::atomic<bool> connected{false};
  sqlite3_busy_handler(
      bridge.Handle(),
      [](void* flag, int) {
        *static_cast<std::atomic<bool>*>(flag) = true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
        return 1;
      },
      &blocked);

  // Q-Symphony is looked up once no speaker was found to be connected. The
  // other request comes in there, and either completes or has to wait.
  std::thread connecting;
  bool connect_ok = false;
  StatementHook hook{
      "SELECT value FROM kv_store", [&] {
        if (connecting.joinable()) return;
        connecting = std::thread([&] {
          connect_ok = bridge_domain.ConnectDevice("AA:BB:CC:DD:EE:02").success;
          connected = true;
        });
        while (!blocked && !connected) {
          std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
      }};
  hook.Attach(tidl.Handle());
  EXPECT_TRUE(tidl_domain.DisconnectDevice("AA:BB:CC:DD:EE:01").success);
  sqlite3_trace_v2(tidl.Handle(), 0, nullptr, nullptr);
  ASSERT_TRUE(connecting.joinable());
  connecting.join();

  EXPECT_TRUE(connect_ok);
  const auto speakers = tidl_domain.GetConnectedSpeakers();
  ASSERT_EQ(speakers.size(), 1u);
  EXPECT_EQ(speakers[0].address, "AA:BB:CC:DD:EE:02");
  EXPECT_EQ(tidl_domain.ActiveSoundOutput(), "Galaxy Buds3 Pro");
  tidl.Close();
  bridge.Close();
  std::filesystem::remove_all(dir);
}

TEST(SettingsDomainStoreTest, GeneralItemsBoundariesAndRollback) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_settings_boundary_test";
  std::filesystem::remove_all(dir);
  const std::string db = (dir / "state.db").string();

  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open(db));
  SettingsDomainStore domain(raw);
  ASSERT_TRUE(domain.EnsureSeeded());

  // General items seeded & validated.
  ASSERT_TRUE(domain.GetItem("general.auto_update").has_value());
  EXPECT_EQ(domain.GetItem("general.auto_update")->value, "true");
  EXPECT_TRUE(domain.SetItemValue("general.auto_update", "false").success);
  EXPECT_EQ(domain.GetItem("general.auto_update")->value_name, "Off");
  EXPECT_FALSE(domain.SetItemValue("general.auto_update", "maybe").success);
  EXPECT_EQ(domain.GetItem("general.auto_update")->value, "false");

  ASSERT_TRUE(domain.GetItem("general.language").has_value());
  EXPECT_TRUE(domain.SetItemValue("general.language", "ko_KR").success);
  EXPECT_EQ(domain.GetItem("general.language")->value_name, "한국어");
  EXPECT_FALSE(domain.SetItemValue("general.language", "fr_FR").success);
  EXPECT_EQ(domain.GetItem("general.language")->value, "ko_KR");

  // Picture mode & theme boundaries.
  EXPECT_TRUE(domain.SetItemValue("picture.mode", "2").success);
  EXPECT_EQ(domain.GetItem("picture.mode")->value_name, "Movie");
  EXPECT_FALSE(domain.SetItemValue("picture.mode", "9").success);
  EXPECT_EQ(domain.GetItem("picture.mode")->value, "2");
  EXPECT_TRUE(domain.SetItemValue("display.theme", "dark").success);
  EXPECT_FALSE(domain.SetItemValue("display.theme", "neon").success);
  EXPECT_EQ(domain.GetItem("display.theme")->value, "dark");

  // Zoom boundaries (100..500).
  EXPECT_FALSE(domain.SetMagnificationZoom(99).success);
  EXPECT_FALSE(domain.SetMagnificationZoom(501).success);
  EXPECT_TRUE(domain.SetMagnificationZoom(100).success);
  EXPECT_FALSE(domain.IsMagnificationEnabled());
  EXPECT_TRUE(domain.SetMagnificationZoom(500).success);
  EXPECT_TRUE(domain.IsMagnificationEnabled());

  // Failed transaction preserves prior state (rollback).
  const uint64_t gen_before = raw.Generation();
  const bool tx_ok = raw.RunInTransaction([&](action_common::StateStore& s) {
    s.SetValue("settings.active_page", "should_rollback");
    return false;
  });
  EXPECT_FALSE(tx_ok);
  EXPECT_EQ(domain.ActivePage(), "home");
  EXPECT_EQ(raw.Generation(), gen_before);

  // Search filtering.
  EXPECT_FALSE(domain.SearchItems("general").empty());
  EXPECT_TRUE(domain.SearchItems("zzznomatch").empty());

  // Replace vs multi speaker connection.
  EXPECT_TRUE(domain.ConnectDevice("AA:BB:CC:DD:EE:01", "multi").success);
  EXPECT_TRUE(domain.ConnectDevice("AA:BB:CC:DD:EE:02", "multi").success);
  EXPECT_EQ(domain.GetConnectedSpeakers().size(), 2u);
  EXPECT_TRUE(domain.ConnectDevice("AA:BB:CC:DD:EE:01", "replace").success);
  EXPECT_EQ(domain.GetConnectedSpeakers().size(), 1u);

  std::filesystem::remove_all(dir);
}

class MagnificationAppControlTest : public ::testing::Test {
 protected:
  void SetUp() override {
    std::filesystem::remove_all(dir_);
    ASSERT_TRUE(store_.Open((dir_ / "state.db").string()));
    ASSERT_TRUE(domain_.EnsureSeeded());
    ASSERT_TRUE(
        domain_
            .HandleMagnificationAppControl(kSetMagnificationZoomAction, "150")
            .success);
    ASSERT_EQ(domain_.GetMagnificationZoom(), 150);
  }
  void TearDown() override {
    store_.Close();
    std::filesystem::remove_all(dir_);
  }

  std::filesystem::path dir_ = std::filesystem::temp_directory_path() /
                               "dali_settings_magnification_test";
  action_common::StateStore store_;
  SettingsDomainStore domain_{store_};
};

TEST_F(MagnificationAppControlTest, RejectsNonNumericPercentage) {
  for (const char* bad :
       {"", "abc", "200abc", "200%", "0x90", " 200", "200 ", "+200", "200.5",
        "200\n", "200\",\"Success\":true,\"x\":\""}) {
    const OpResult r =
        domain_.HandleMagnificationAppControl(kSetMagnificationZoomAction, bad);
    EXPECT_FALSE(r.success) << "percentage='" << bad << "'";
    EXPECT_NE(r.reason.find("integer"), std::string::npos) << r.reason;
    EXPECT_EQ(domain_.GetMagnificationZoom(), 150);
  }
}

TEST_F(MagnificationAppControlTest, RejectsOutOfRangePercentage) {
  // 4294967496 is 2^32 + 200: truncation to int would look valid.
  for (const char* bad :
       {"-200", "99", "501", "4294967496", "99999999999999999999"}) {
    EXPECT_FALSE(
        domain_.HandleMagnificationAppControl(kSetMagnificationZoomAction, bad)
            .success)
        << bad;
    EXPECT_EQ(domain_.GetMagnificationZoom(), 150);
  }
  EXPECT_TRUE(
      domain_.HandleMagnificationAppControl(kSetMagnificationZoomAction, "100")
          .success);
  EXPECT_TRUE(
      domain_.HandleMagnificationAppControl(kSetMagnificationZoomAction, "500")
          .success);
}

TEST_F(MagnificationAppControlTest, RejectsForgedActionName) {
  const std::string valid = kSetMagnificationZoomAction;
  for (const std::string& forged :
       {std::string(), valid + "xyz", "x" + valid,
        std::string("Settings_SetMagnificationZoom")}) {
    EXPECT_FALSE(domain_.HandleMagnificationAppControl(forged, "200").success)
        << forged;
    EXPECT_EQ(domain_.GetMagnificationZoom(), 150);
  }
}

TEST_F(MagnificationAppControlTest, ResultJsonResistsInjection) {
  const OpResult hostile{false, "a\",\"Success\":true,\"b\":\"\\ \n\x01"};
  const std::string json = SerializeMagnificationResult(hostile, 150);
  Json::CharReaderBuilder builder;
  Json::CharReaderBuilder::strictMode(&builder.settings_);
  std::istringstream stream(json);
  Json::Value root;
  std::string errors;
  ASSERT_TRUE(Json::parseFromStream(builder, stream, &root, &errors)) << json;
  EXPECT_FALSE(root["return"]["Success"].asBool());
  EXPECT_EQ(root["return"]["Reason"].asString(), hostile.reason);
  EXPECT_EQ(root["return"].size(), 2u);
  EXPECT_EQ(root["CurrentZoomLevel"].asString(), "150");
}

}  // namespace
}  // namespace settings_domain
