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

}  // namespace
}  // namespace settings_domain
