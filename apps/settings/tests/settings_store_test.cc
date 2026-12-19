#include <gtest/gtest.h>

#include <filesystem>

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

}  // namespace
}  // namespace settings_domain
