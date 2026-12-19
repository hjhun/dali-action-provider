#include "model/iot_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class IotModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_iot_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(IotModelTest, SeedQueryControlSceneAndPersistence) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    iot_domain::IotModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.GetLocations().size(), 2u);
    EXPECT_TRUE(model.GetSelfLocation().has_value());
    EXPECT_EQ(model.GetSelfDevices().size(), 6u);
    EXPECT_EQ(model.GetDevices("", "My Home", "", "Living Room").size(), 4u);
    EXPECT_TRUE(model.GetDevices("", "Unknown Home").empty());

    EXPECT_FALSE(model.GetSupportedCommands("dev-ac").empty());
    EXPECT_TRUE(model
                    .ControlDevice("dev-ac", "main",
                                   "thermostatCoolingSetpoint",
                                   "setCoolingSetpoint", "[20]")
                    .success);
    EXPECT_TRUE(model.RunScene("sc-movie").success);
    EXPECT_EQ(model.LastSceneRun(), "Movie Night");
    EXPECT_TRUE(model.ShowCamera("dev-cam").success);
    EXPECT_TRUE(model.ShowScreen("mapview").success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  iot_domain::IotModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.LastSceneRun(), "Movie Night");
  EXPECT_EQ(model2.CurrentScreen(), "mapview");
  const auto caps =
      model2.GetCapabilityStatuses("dev-light", {"switchLevel"}, "main");
  ASSERT_EQ(caps.size(), 1u);
  EXPECT_EQ(caps[0].value, "25");
}

TEST_F(IotModelTest, RejectsUnknownDevicesCommandsAndScenes) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  iot_domain::IotModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_FALSE(model.ControlDevice("missing-dev", "main", "switch", "off", "[]")
                   .success);
  EXPECT_FALSE(
      model.ControlDevice("dev-ac", "main", "bogusCap", "doIt", "[]").success);
  EXPECT_FALSE(model.RunScene("missing-scene").success);
  EXPECT_FALSE(model.ShowCamera("missing-cam").success);
  EXPECT_EQ(model.LastSceneRun(), "None");
}

}  // namespace
