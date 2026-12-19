#include "model/securitycenter_model.h"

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

TEST(SecuritycenterModelTest, AppControlsAndPermissionPersistence) {
  TempDb db("securitycenter_model_test");
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db.path()));
    securitycenter_domain::SecuritycenterModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.ListPermissions().size(), 4u);
    EXPECT_EQ(model.ActivePanel(), "status");

    auto r = model.HandleAppControl(
        "App_SecurityCenter.Action.Security_ChangeCameraPermission", "YouTube");
    EXPECT_TRUE(r.success);
    EXPECT_EQ(r.panel, "camera");
    EXPECT_EQ(r.selected_app, "YouTube");

    EXPECT_TRUE(model.SetCameraPermission("YouTube", true).success);
    EXPECT_FALSE(model.SetCameraPermission("NoSuchApp", true).success);

    EXPECT_EQ(
        model.HandleAppControl("App_SecurityCenter.Action.Security_ShowEDP", "")
            .panel,
        "edp");
    EXPECT_EQ(model
                  .HandleAppControl(
                      "App_SecurityCenter.Action.Security_ShowWhitepaper", "")
                  .panel,
              "whitepaper");
    EXPECT_EQ(model
                  .HandleAppControl(
                      "App_SecurityCenter.Action.Security_ShowBugBounty", "")
                  .panel,
              "bugbounty");
    EXPECT_FALSE(model.HandleAppControl("App_SecurityCenter.Action.Unknown", "")
                     .success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db.path()));
  securitycenter_domain::SecuritycenterModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.ActivePanel(), "bugbounty");
  bool yt_cam = false;
  for (const auto& p : model2.ListPermissions()) {
    if (p.app_name == "YouTube") yt_cam = p.camera_allowed;
  }
  EXPECT_TRUE(yt_cam);
}

}  // namespace
