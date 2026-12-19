#include "model/gaming_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class GamingModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_gaming_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(GamingModelTest, SeedBookmarkLaunchGenreAndPersistence) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    gaming_domain::GamingModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.GetRecentlyPlayed().size(), 6u);
    EXPECT_EQ(model.GetBookmarks().size(), 3u);
    EXPECT_EQ(model.GetConnectedConsoles().size(), 3u);
    EXPECT_EQ(model.GetSubscriptions().size(), 2u);

    EXPECT_TRUE(model.AddBookmark("gm-3", "Starfield").success);
    EXPECT_EQ(model.GetBookmarks().size(), 4u);
    EXPECT_TRUE(model.LaunchGame("gm-3", "Starfield", "xbox").success);
    EXPECT_EQ(model.GetLastPlayed()->id, "gm-3");
    EXPECT_TRUE(model.SetGameBarGenre("rpg").success);
    EXPECT_EQ(model.CurrentGenre(), "rpg");
    EXPECT_TRUE(model.CloseGameBar().success);
    EXPECT_FALSE(model.IsGameBarOpen());
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  gaming_domain::GamingModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetBookmarks().size(), 4u);
  EXPECT_EQ(model2.ActiveGameTitle(), "Starfield");
  EXPECT_EQ(model2.CurrentGenre(), "rpg");
  EXPECT_FALSE(model2.IsGameBarOpen());
}

TEST_F(GamingModelTest, GenreOverrideAndInvalidInputsPreserveState) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  gaming_domain::GamingModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_FALSE(model.SetGameBarGenre("invalid_genre").success);
  EXPECT_EQ(model.CurrentGenre(), "fps");

  ASSERT_TRUE(model.SetGenreEnabled(false).success);
  const auto blocked = model.SetGameBarGenre("rts");
  EXPECT_FALSE(blocked.success);
  EXPECT_NE(blocked.reason.find("rejected:"), std::string::npos);
  EXPECT_EQ(model.CurrentGenre(), "fps");

  // Removing non-bookmarked game fails cleanly
  EXPECT_FALSE(model.RemoveBookmark("gm-3", "Starfield").success);
  // Launching with unknown service fails cleanly
  EXPECT_FALSE(model.LaunchGame("gm-3", "Starfield", "bogus").success);
}

}  // namespace
