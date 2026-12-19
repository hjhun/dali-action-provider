#include "model/music_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class MusicModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_music_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(MusicModelTest, SeedQueuePlaylistLibraryPodcastAndTransport) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    music_domain::MusicModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.ListTracks().size(), 6u);
    EXPECT_EQ(model.GetQueue().size(), 3u);
    EXPECT_EQ(model.ListPlaylists().size(), 2u);
    EXPECT_EQ(model.GetPodcastEpisodes("POD-001").size(), 2u);

    EXPECT_TRUE(model.AddToQueue("TRK-004", "").success);
    EXPECT_EQ(model.GetQueue().size(), 4u);
    EXPECT_TRUE(model.RemoveFromQueue("TRK-004", "").success);
    EXPECT_EQ(model.GetQueue().size(), 3u);

    EXPECT_TRUE(model.AddToPlaylist("TRK-005", "", "PL-001", "").success);
    EXPECT_EQ(model.GetPlaylistTracks("PL-001").size(), 4u);
    EXPECT_TRUE(model.RemoveFromPlaylist("TRK-005", "", "PL-001", "").success);

    EXPECT_TRUE(model.AddToLibrary("TRK-005", "").success);
    EXPECT_TRUE(model.RemoveFromLibrary("TRK-005", "").success);
    EXPECT_TRUE(model.SetAffinity("TRK-004", "", "liked").success);
    EXPECT_EQ(model.FindTrack("TRK-004")->affinity, "liked");

    EXPECT_TRUE(model.SetPlaybackState("on", "one", "1.25").success);
    EXPECT_TRUE(model.Control("seek", std::nullopt, 120).success);
    EXPECT_TRUE(model.Control("pause").success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  music_domain::MusicModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetPlaybackState().shuffle, "on");
  EXPECT_EQ(model2.GetPlaybackState().position_sec, 120);
  EXPECT_EQ(model2.GetPlaybackState().status, "paused");
}

TEST_F(MusicModelTest, NegativePathsPreserveState) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  music_domain::MusicModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_FALSE(model.Control("explode").success);
  EXPECT_FALSE(model.SetAffinity("TRK-001", "", "love").success);
  EXPECT_FALSE(model.PlayFile("/tmp/../etc/passwd").success);
  EXPECT_FALSE(model.RemoveFromLibrary("TRK-005", "").success);
  EXPECT_FALSE(model.SearchAndPlay("NoSuchSongXYZ").success);
  EXPECT_EQ(model.GetPlaybackState().current_id, "TRK-001");
}

}  // namespace
