#include "model/art_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class ArtModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_art_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(ArtModelTest, SeedShowFavoritesSearchAndPersistence) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    art_domain::ArtModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.ListAll().size(), 6u);
    EXPECT_EQ(model.GetFavorites().size(), 3u);
    ASSERT_TRUE(model.GetCurrent().has_value());
    EXPECT_EQ(model.GetCurrent()->id, "ART-001");

    // Search matches title/artist/collection
    const auto gogh = model.Search("van Gogh", 10);
    ASSERT_EQ(gogh.size(), 1u);
    EXPECT_EQ(gogh[0].id, "ART-001");

    // Show next artwork
    EXPECT_TRUE(model.Show(std::nullopt).success);
    EXPECT_EQ(model.GetCurrent()->id, "ART-002");

    // Add/Remove favorites
    art_domain::ArtworkItem wave;
    wave.id = "ART-003";
    wave.title = "The Great Wave off Kanagawa";
    EXPECT_TRUE(model.AddToFavorites(wave).success);
    EXPECT_EQ(model.GetFavorites().size(), 4u);
    EXPECT_TRUE(model.RemoveFromFavorites(wave).success);
    EXPECT_EQ(model.GetFavorites().size(), 3u);

    // Custom artwork
    EXPECT_TRUE(
        model.ShowCustom("/opt/usr/home/owner/media/photo1.jpg").success);
    EXPECT_TRUE(model.IsCustomActive());
    EXPECT_EQ(model.GetCurrent()->id, "ART-CUSTOM");

    // Matte
    EXPECT_TRUE(model.SetActiveMatte("None · Full Bleed"));
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  art_domain::ArtModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetCurrent()->id, "ART-CUSTOM");
  EXPECT_EQ(model2.ActiveMatte(), "None · Full Bleed");
}

TEST_F(ArtModelTest, NegativePathsPreserveState) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  art_domain::ArtModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_FALSE(model.ShowCustom("").success);
  EXPECT_FALSE(model.ShowCustom("/tmp/../etc/passwd").success);
  EXPECT_FALSE(model.IsCustomActive());
  EXPECT_EQ(model.GetCurrent()->id, "ART-001");

  art_domain::ArtworkItem empty;
  EXPECT_FALSE(model.Show(empty).success);
  EXPECT_FALSE(model.AddToFavorites(empty).success);

  art_domain::ArtworkItem not_fav;
  not_fav.id = "ART-004";
  not_fav.title = "Girl with a Pearl Earring";
  EXPECT_FALSE(model.RemoveFromFavorites(not_fav).success);
  EXPECT_EQ(model.GetFavorites().size(), 3u);
}

}  // namespace
