#include "model/presentation_model.h"

#include <gtest/gtest.h>

#include <filesystem>

namespace {

class TempDb {
 public:
  explicit TempDb(const char* name)
      : path_((std::filesystem::temp_directory_path() /
               (std::string(name) + ".db"))
                  .string()) {
    std::filesystem::remove(path_);
    std::filesystem::remove(path_ + "-wal");
    std::filesystem::remove(path_ + "-shm");
  }
  ~TempDb() {
    std::filesystem::remove(path_);
    std::filesystem::remove(path_ + "-wal");
    std::filesystem::remove(path_ + "-shm");
  }
  const std::string& path() const { return path_; }

 private:
  std::string path_;
};

TEST(PresentationModelTest, ShowNudgeAndHistoryPersistence) {
  TempDb db("presentation_model_test");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    presentation_domain::PresentationModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    EXPECT_EQ(model.ActiveNudge().title, "Smart Viewing Tip");
    EXPECT_FALSE(model.ShowNudge("Empty", {}).success);

    EXPECT_TRUE(
        model
            .ShowNudge("Energy Saver", {{"text", "Dim screen after 22:00"},
                                        {"action", "Enable"}})
            .success);
    EXPECT_EQ(model.ActiveNudge().title, "Energy Saver");
    EXPECT_EQ(model.History(5).size(), 2u);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  presentation_domain::PresentationModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.ActiveNudge().title, "Energy Saver");
  ASSERT_EQ(model2.ActiveNudge().contents.size(), 2u);
  EXPECT_EQ(model2.ActiveNudge().contents[1].type, "action");
}

}  // namespace
