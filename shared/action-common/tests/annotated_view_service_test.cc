#include "action_common/annotated_view_service.h"

#include <gtest/gtest.h>

namespace action_common {
namespace {

class AnnotatedViewServiceTest : public ::testing::Test {
 protected:
  void SetUp() override {
    AnnotatedViewEntry entry;
    entry.id = "app.play";
    entry.type = "Button";
    entry.description = "Starts playback";
    entry.extra = "action=Play";
    entry.screen_bounds = {110, 220, 300, 40};
    entry.window_bounds = {10, 20, 300, 40};
    entry.is_enabled = false;
    entry.annotation_name = "Play";
    entry.annotation_role = "button";
    entry.annotation_value = "paused";
    registry_.Register(entry);
    AnnotatedViewEntry list;
    list.id = "app.list";
    registry_.Register(list);
    service_ = provider_.CreateService("org.tizen.client", "instance-1");
  }

  AnnotatedViewRegistry registry_;
  AnnotatedViewProvider provider_{registry_};
  std::unique_ptr<rpc_port::implview::stub::TizenActionView::ServiceBase>
      service_;
};

TEST_F(AnnotatedViewServiceTest, KeepsTheClientIdentity) {
  EXPECT_EQ(service_->GetSender(), "org.tizen.client");
  EXPECT_EQ(service_->GetInstance(), "instance-1");
}

TEST_F(AnnotatedViewServiceTest, FindByIdReturnsEveryField) {
  rpc_port::implview::TizenEntityView view;
  ASSERT_TRUE(service_->FindById("app.play", view).GetSuccess());
  EXPECT_EQ(view.GetId(), "app.play");
  EXPECT_EQ(view.GetType(), "Button");
  EXPECT_EQ(view.GetDescription(), "Starts playback");
  EXPECT_EQ(view.GetExtra(), "action=Play");
  EXPECT_EQ(view.GetScreenBounds().GetX(), 110);
  EXPECT_EQ(view.GetScreenBounds().GetY(), 220);
  EXPECT_EQ(view.GetWindowBounds().GetX(), 10);
  EXPECT_EQ(view.GetWindowBounds().GetWidth(), 300);
  EXPECT_EQ(view.GetWindowBounds().GetHeight(), 40);
  EXPECT_EQ(view.GetIsFocused(), false);
  EXPECT_EQ(view.GetIsEnabled(), false);
  EXPECT_EQ(view.GetAnnotation().GetEntityId(), "Play");
  EXPECT_EQ(view.GetAnnotation().GetEntityType(), "button");
  EXPECT_EQ(view.GetAnnotation().GetEntityInfo(), "paused");
}

TEST_F(AnnotatedViewServiceTest, MissingViewReportsTheRegistryReason) {
  rpc_port::implview::TizenEntityView view;
  const auto status = service_->FindById("app.none", view);
  EXPECT_FALSE(status.GetSuccess());
  EXPECT_NE(status.GetReason().find("View not found: app.none"),
            std::string::npos);
}

TEST_F(AnnotatedViewServiceTest, ListReplacesThePreviousContent) {
  std::vector<rpc_port::implview::TizenEntityView> views(5);
  ASSERT_TRUE(service_->GetAnnotatedViews(views).GetSuccess());
  ASSERT_EQ(views.size(), 2u);
  EXPECT_EQ(views[0].GetId(), "app.play");
  EXPECT_EQ(views[1].GetId(), "app.list");
}

TEST_F(AnnotatedViewServiceTest, FocusedViewFollowsTheRegistry) {
  rpc_port::implview::TizenEntityView view;
  EXPECT_FALSE(service_->GetFocusedView(view).GetSuccess());
  registry_.SetFocused("app.list");
  ASSERT_TRUE(service_->GetFocusedView(view).GetSuccess());
  EXPECT_EQ(view.GetId(), "app.list");
  EXPECT_EQ(view.GetIsFocused(), true);
}

TEST_F(AnnotatedViewServiceTest, ScreenSummaryIsRefusedWithAReason) {
  std::optional<rpc_port::implview::TizenEntityScreenSummary> screen;
  const auto status = service_->GetScreenSummary(screen);
  EXPECT_FALSE(status.GetSuccess());
  EXPECT_EQ(status.GetReason(), "GetScreenSummary is not enabled");
  EXPECT_FALSE(screen.has_value());
}

}  // namespace
}  // namespace action_common
