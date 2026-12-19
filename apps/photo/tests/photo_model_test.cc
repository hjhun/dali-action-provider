#include <gtest/gtest.h>

#include <filesystem>

#include "model/photo_model.h"

namespace photo_domain {
namespace {

TEST(PhotoModelTest, SeedCrudSearchMemoriesSlideshowAndPhoneStorage) {
  const auto dir =
      std::filesystem::temp_directory_path() / "dali_photo_model_test";
  std::filesystem::remove_all(dir);
  action_common::StateStore raw;
  ASSERT_TRUE(raw.Open((dir / "state.db").string()));

  PhotoModel model(raw);
  ASSERT_TRUE(model.EnsureSeeded());
  EXPECT_EQ(model.PhotoCount(), 6);

  // AddPhoto + invalid source negative check.
  PhotoItem bad;
  bad.source = "invalid_source";
  PhotoItem unused;
  EXPECT_FALSE(model.AddPhoto(bad, unused).success);

  PhotoItem in;
  in.location = "Gyeongju";
  in.date = "2026-12-19T12:00:00";
  in.note = "Temple sunrise";
  in.source = "gallery";
  in.people = {"Mina"};
  PhotoItem created;
  EXPECT_TRUE(model.AddPhoto(in, created).success);
  EXPECT_FALSE(created.id.empty());

  // Search by location / person / source.
  PhotoQuery q;
  q.location = "gyeongju";
  EXPECT_EQ(model.Search(q).size(), 1u);

  // Memories & PlayMemory.
  const auto feed = model.GetMemories();
  ASSERT_GE(feed.memories.size(), 3u);
  EXPECT_EQ(feed.recommendation_index, 0);
  EXPECT_TRUE(model.PlayMemory("mem-1").success);
  EXPECT_TRUE(model.IsSlideshowRunning());
  EXPECT_FALSE(model.PlayMemory("mem-missing").success);

  // Slideshow start/stop + not-running error.
  EXPECT_TRUE(model.StopSlideshow().success);
  const auto stop_err = model.StopSlideshow();
  EXPECT_FALSE(stop_err.success);
  EXPECT_NE(stop_err.reason.find("not-running"), std::string::npos);

  std::vector<PhotoItem> playing;
  EXPECT_TRUE(model.StartSlideshow({"pho-1", "pho-2"}, playing).success);
  EXPECT_EQ(playing.size(), 2u);
  EXPECT_EQ(model.GetCurrentPhoto()->id, "pho-1");

  // Art Mode / Generative Photo / OpenSource.
  EXPECT_TRUE(model.ShowInArtMode(std::nullopt).success);
  EXPECT_EQ(model.ActiveSource(), "art_mode");
  EXPECT_TRUE(model.OpenInGenerativePhoto("pho-2").success);
  EXPECT_EQ(model.ActiveSource(), "generative_photo");
  EXPECT_FALSE(model.OpenSource("bogus").success);

  // Storage Share Plugin domain logic.
  const auto devs = model.ListPhoneDevices();
  ASSERT_EQ(devs.size(), 2u);
  // Ambiguous (no name/mac with 2 paired devices) -> gadget_launched.
  EXPECT_EQ(model.OpenPhoneStorage("", "").status, "gadget_launched");
  // Connect specific phone -> connected -> already_connected.
  const auto r1 = model.OpenPhoneStorage("Galaxy S25", "");
  EXPECT_EQ(r1.status, "connected");
  const auto r2 = model.OpenPhoneStorage("", r1.device_mac);
  EXPECT_EQ(r2.status, "already_connected");

  // Delete photo + rollback.
  EXPECT_TRUE(model.DeletePhotos({created.id}).success);
  EXPECT_FALSE(model.DeletePhotos({"pho-9999"}).success);
  const int before = model.PhotoCount();
  EXPECT_FALSE(raw.RunInTransaction([&](action_common::StateStore& s) {
    s.Exec("DELETE FROM photos;");
    return false;
  }));
  EXPECT_EQ(model.PhotoCount(), before);

  std::filesystem::remove_all(dir);
}

}  // namespace
}  // namespace photo_domain
