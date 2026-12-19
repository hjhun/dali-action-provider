#include "model/broadcast_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class BroadcastModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_broadcast_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(BroadcastModelTest, SeedTunePvrFavoritesReservationsAndRestore) {
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    broadcast_domain::BroadcastModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.ListChannels(false).size(), 6u);
    EXPECT_EQ(model.GetDeletedChannels().size(), 1u);
    EXPECT_EQ(model.GetFavoriteLists().size(), 2u);
    EXPECT_EQ(model.GetReservations().size(), 2u);
    EXPECT_EQ(model.GetPvrRecordings().size(), 2u);

    // Tune / Raise / Lower / Previous
    broadcast_domain::ChannelItem ch;
    ASSERT_TRUE(model.TuneChannel(7, 1, "KBS2", &ch).success);
    EXPECT_EQ(ch.major, 7);
    ASSERT_TRUE(model.TunePreviousChannel(&ch).success);
    EXPECT_EQ(ch.major, 9);
    ASSERT_TRUE(model.RaiseChannel(&ch).success);
    ASSERT_TRUE(model.LowerChannel(&ch).success);

    // Favorites
    EXPECT_TRUE(model.AddChannelToFavoriteList(1, 5, 1, "SBS").success);
    EXPECT_TRUE(model.IsChannelInFavoriteList(1, 5, 1));
    EXPECT_TRUE(model.RemoveChannelFromFavoriteList(1, 5, 1, "SBS").success);
    EXPECT_FALSE(model.IsChannelInFavoriteList(1, 5, 1));

    // Reservations
    broadcast_domain::ReservationItem r;
    r.channel = {5, 1, "SBS", "", "", 1, false};
    r.program_title = "Late Show";
    r.start_time = "2026-12-21T00:00:00Z";
    r.kind = "recording";
    broadcast_domain::ReservationItem saved;
    ASSERT_TRUE(model.AddReservation(r, &saved).success);
    EXPECT_EQ(model.GetReservations().size(), 3u);
    EXPECT_TRUE(model.CancelReservation(saved.id).success);

    // PVR
    broadcast_domain::RecordingItem rec;
    ASSERT_TRUE(model.StartPvrRecording(9, 1, "KBS1", &rec).success);
    EXPECT_TRUE(model.GetPvrState().recording);
    EXPECT_TRUE(model.StopPvrRecording().success);
    EXPECT_TRUE(model.StartPvrTimeshift().success);
    EXPECT_TRUE(model.ControlPvr("pause").success);
    EXPECT_TRUE(model.StopPvrTimeshift().success);
    EXPECT_TRUE(model.DeletePvrRecording(rec.path).success);

    // Delete & Restore
    EXPECT_TRUE(
        model.DeleteChannels({{5, 1, "SBS", "", "", 1, false}}).success);
    EXPECT_EQ(model.GetDeletedChannels().size(), 2u);
    EXPECT_TRUE(model.RestoreAllDeletedChannels().success);
    EXPECT_EQ(model.GetDeletedChannels().size(), 0u);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  broadcast_domain::BroadcastModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.GetDeletedChannels().size(), 0u);
}

TEST_F(BroadcastModelTest, NegativePathsPreserveState) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  broadcast_domain::BroadcastModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  EXPECT_FALSE(model.TuneChannel(21, 1, "Old Promo").success);  // deleted
  EXPECT_FALSE(model.TuneChannel(999, 0, "Ghost").success);
  EXPECT_FALSE(model.SetSource("quantum_tv").success);
  EXPECT_FALSE(model.ControlPvr("teleport").success);
  EXPECT_FALSE(model.CancelReservation("RES-MISSING").success);
  EXPECT_FALSE(model.DeletePvrRecording("/no/such.ts").success);

  broadcast_domain::ReservationItem bad;
  bad.channel = {9, 1, "KBS1", "", "", 1, false};
  bad.start_time = "2026-12-20T12:00:00Z";
  bad.kind = "invalid_kind";
  EXPECT_FALSE(model.AddReservation(bad).success);
  EXPECT_EQ(model.GetReservations().size(), 2u);
}

}  // namespace
