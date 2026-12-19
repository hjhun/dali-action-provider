#include "model/browser_model.h"

#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>

namespace {

class BrowserModelTest : public ::testing::Test {
 protected:
  void SetUp() override {
    tmp_dir_ = std::filesystem::temp_directory_path() /
               ("dali_browser_test_" + std::to_string(::getpid()));
    std::filesystem::remove_all(tmp_dir_);
    std::filesystem::create_directories(tmp_dir_);
    db_path_ = (tmp_dir_ / "state.db").string();
  }

  void TearDown() override { std::filesystem::remove_all(tmp_dir_); }

  std::filesystem::path tmp_dir_;
  std::string db_path_;
};

TEST_F(BrowserModelTest, SeedOpenTabsBookmarksMediaAndPersistence) {
  std::string saved_bm_id;
  {
    action_common::StateStore store;
    ASSERT_TRUE(store.Open(db_path_));
    browser_domain::BrowserModel model(store);
    ASSERT_TRUE(model.EnsureSeeded());
    ASSERT_TRUE(model.EnsureSeeded());

    EXPECT_EQ(model.GetTabs().size(), 3u);
    EXPECT_TRUE(model.OpenPage("example.com/guide", "Example Guide").success);
    EXPECT_EQ(model.GetCurrentPage()->url, "http://example.com/guide");

    EXPECT_TRUE(model.SearchWeb("tizen dali").success);
    EXPECT_NE(model.GetCurrentPage()->url.find("tizen+dali"),
              std::string::npos);

    std::optional<browser_domain::PageListEntry> saved;
    EXPECT_TRUE(
        model
            .UpdatePageList("save", "bookmark", std::nullopt,
                            browser_domain::WebPage{"https://example.org",
                                                    "Example Org", "Saved"},
                            &saved)
            .success);
    ASSERT_TRUE(saved.has_value());
    saved_bm_id = saved->id;

    EXPECT_TRUE(model.ControlMedia("pause").success);
    EXPECT_TRUE(model.ControlMedia("seek", 150).success);
    EXPECT_EQ(model.GetMedia()->position_sec, 150);
    EXPECT_TRUE(
        model.SetScreenOption("zoom", std::nullopt, "set", 150).success);
    EXPECT_EQ(model.ZoomPercent(), 150);
    EXPECT_TRUE(model.GoToScreen("bookmarks").success);
  }

  action_common::StateStore store2;
  ASSERT_TRUE(store2.Open(db_path_));
  browser_domain::BrowserModel model2(store2);
  ASSERT_TRUE(model2.EnsureSeeded());
  EXPECT_EQ(model2.ZoomPercent(), 150);
  EXPECT_EQ(model2.CurrentScreen(), "bookmarks");
  EXPECT_EQ(model2.GetMedia()->position_sec, 150);
  EXPECT_FALSE(model2.SearchPageList("bookmark", "Example Org").empty());
  EXPECT_TRUE(model2
                  .UpdatePageList("remove", "bookmark", saved_bm_id,
                                  std::nullopt, nullptr)
                  .success);
  EXPECT_TRUE(model2.SearchPageList("bookmark", "Example Org").empty());
}

TEST_F(BrowserModelTest, RejectsUnsafeSchemesAndInvalidInputsAndSecretTabs) {
  action_common::StateStore store;
  ASSERT_TRUE(store.Open(db_path_));
  browser_domain::BrowserModel model(store);
  ASSERT_TRUE(model.EnsureSeeded());

  // Unsafe schemes must be refused with "rejected:"
  const auto r1 = model.OpenPage("javascript:alert(1)");
  EXPECT_FALSE(r1.success);
  EXPECT_NE(r1.reason.find("rejected:"), std::string::npos);

  const auto r2 = model.OpenPage("file:///etc/passwd");
  EXPECT_FALSE(r2.success);
  EXPECT_NE(r2.reason.find("rejected:"), std::string::npos);

  // Empty search keyword fails with "invalid:"
  const auto r3 = model.SearchWeb("   ");
  EXPECT_FALSE(r3.success);
  EXPECT_NE(r3.reason.find("invalid:"), std::string::npos);

  // Bookmark save requires Page.Title
  EXPECT_FALSE(
      model
          .UpdatePageList("save", "bookmark", std::nullopt,
                          browser_domain::WebPage{"https://a.com", "", ""},
                          nullptr)
          .success);

  // Zoom bounds
  EXPECT_FALSE(model.SetScreenOption("zoom", std::nullopt, "set", 999).success);
  EXPECT_EQ(model.ZoomPercent(), 100);

  // Secret tab switches to secret mode and closes regular tabs
  std::optional<browser_domain::BrowserTab> secret_tab;
  EXPECT_TRUE(model
                  .ControlTab("create",
                              browser_domain::WebPage{"https://secret.example",
                                                      "Secret", ""},
                              std::nullopt, std::nullopt, true, &secret_tab)
                  .success);
  ASSERT_TRUE(secret_tab.has_value());
  EXPECT_TRUE(secret_tab->secret);
  EXPECT_EQ(model.GetTabs().size(), 1u);
}

}  // namespace
