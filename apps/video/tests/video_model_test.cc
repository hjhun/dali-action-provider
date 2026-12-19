#include "model/video_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class VideoModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_video_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(VideoModelTest, SeedSearchSeriesWatchlistAndTransport) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    video_domain::VideoModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.ListVideos().size(), 8u);
    EXPECT_EQ(model.ListSeries().size(), 2u);
    EXPECT_EQ(model.GetSeriesEpisodes("SER-001").size(), 2u);
    EXPECT_EQ(model.WatchlistVideos().size(), 2u);

    const auto scifi = model.SearchVideos("", "Sci-Fi");
    EXPECT_GE(scifi.size(), 3u);

    EXPECT_TRUE(model.AddToWatchlist("VID-003", "").success);
    EXPECT_EQ(model.WatchlistVideos().size(), 3u);
    EXPECT_TRUE(model.RemoveFromWatchlist("VID-003", "").success);
    EXPECT_EQ(model.WatchlistVideos().size(), 2u);

    EXPECT_TRUE(model.Control("pause").success);
    EXPECT_EQ(model.GetPlaybackState().status, "paused");
    EXPECT_TRUE(model.Control("seek", std::nullopt, 600).success);
    EXPECT_EQ(model.GetPlaybackState().position_sec, 600);
    EXPECT_TRUE(model.SetPlaybackState("on", "all", "1.5").success);
    EXPECT_EQ(model.GetPlaybackState().speed, "1.5");
    EXPECT_TRUE(model.SetSubtitle(false, "ko").success);
    EXPECT_FALSE(model.GetPlaybackState().subtitle_enabled);
    EXPECT_EQ(model.GetPlaybackState().subtitle_lang, "ko");
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  video_domain::VideoModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetPlaybackState().speed, "1.5");
  EXPECT_EQ(model2.GetPlaybackState().position_sec, 600);
}

TEST_F(VideoModelTest, NegativePathsPreserveState) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  video_domain::VideoModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_FALSE(model.Control("warp_speed").success);
  EXPECT_FALSE(
      model.SetPlaybackState("maybe", std::nullopt, std::nullopt).success);
  EXPECT_FALSE(
      model.SetPlaybackState(std::nullopt, std::nullopt, "9.9").success);
  EXPECT_FALSE(model.PlayFile("/tmp/../secret.mp4").success);
  EXPECT_FALSE(model.RemoveFromWatchlist("VID-003", "").success);
  EXPECT_FALSE(model.SearchAndPlay("NonExistentMovieXYZ").success);
  EXPECT_EQ(model.GetPlaybackState().current_id, "VID-001");
}

}  // namespace
