#include "model/screenshare_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class ScreenshareModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_screenshare_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(ScreenshareModelTest, SeedControlAndPersistence) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    screenshare_domain::ScreenshareModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());  // idempotent

    auto active = model.GetActiveSession();
    ASSERT_TRUE(active.has_value());
    EXPECT_EQ(active->protocol, "miracast");
    EXPECT_EQ(active->mode, "media_cast");
    EXPECT_FALSE(active->supported_operations.empty());

    EXPECT_TRUE(model.Control("pause").success);
    EXPECT_TRUE(model.Control("seek", std::nullopt, 120).success);
    EXPECT_TRUE(model.Control("skip_forward", 15).success);
    EXPECT_EQ(model.GetActiveSession()->position_sec, 135);
    EXPECT_TRUE(model.Control("skip_backward", 5).success);
    EXPECT_EQ(model.GetActiveSession()->position_sec, 130);
    EXPECT_TRUE(model.Control("item_next").success);
    EXPECT_EQ(model.GetActiveSession()->track_index, 2);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  screenshare_domain::ScreenshareModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  auto s = model2.GetActiveSession();
  ASSERT_TRUE(s.has_value());
  EXPECT_EQ(s->track_index, 2);
  EXPECT_EQ(s->state, "playing");
}

TEST_F(ScreenshareModelTest, RejectsStopAndInactiveAndMirroringControls) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  screenshare_domain::ScreenshareModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  // PlaybackCommand "stop" must always be rejected.
  const auto stop_cmd = model.Control("stop");
  EXPECT_FALSE(stop_cmd.success);
  EXPECT_NE(stop_cmd.reason.find("rejected:"), std::string::npos);
  EXPECT_TRUE(model.GetActiveSession().has_value());

  // Out-of-bounds seek preserves position.
  const int before_pos = model.GetActiveSession()->position_sec;
  EXPECT_FALSE(model.Control("seek", std::nullopt, 9999).success);
  EXPECT_EQ(model.GetActiveSession()->position_sec, before_pos);

  // Mirroring mode clears SupportedOperations and rejects play/pause.
  ASSERT_TRUE(model.SetMode("mirroring").success);
  EXPECT_TRUE(model.GetActiveSession()->supported_operations.empty());
  EXPECT_FALSE(model.Control("pause").success);

  // Stop disconnects cleanly; second Stop and Control return not-running.
  EXPECT_TRUE(model.Stop().success);
  EXPECT_FALSE(model.GetActiveSession().has_value());
  EXPECT_FALSE(model.Stop().success);
  EXPECT_FALSE(model.Control("play").success);

  // Reconnect preset restores active session.
  EXPECT_FALSE(model.ConnectPreset("unknown").success);
  EXPECT_TRUE(model.ConnectPreset("src-mbp").success);
  EXPECT_EQ(model.GetActiveSession()->protocol, "airplay");
}

}  // namespace
