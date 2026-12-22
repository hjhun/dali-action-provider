#include <gtest/gtest.h>

#include <deque>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "action_common/coalesced_task.h"
#include "action_common/focus_path.h"

namespace action_common {
namespace {

class FakeLoop {
 public:
  CoalescedTask::Poster Poster() {
    return
        [this](std::function<void()> fn) { queue_.push_back(std::move(fn)); };
  }
  void RunOne() {
    auto fn = std::move(queue_.front());
    queue_.pop_front();
    fn();
  }
  size_t Size() const { return queue_.size(); }

 private:
  std::deque<std::function<void()>> queue_;
};

TEST(CoalescedTaskTest, RequestsBeforeTheRunShareIt) {
  FakeLoop loop;
  int runs = 0;
  CoalescedTask task(loop.Poster(), [&runs] { ++runs; });
  for (int i = 0; i < 3; ++i) task.Schedule();
  EXPECT_EQ(runs, 0);
  ASSERT_EQ(loop.Size(), 1u);
  loop.RunOne();
  EXPECT_EQ(runs, 1);
  task.Schedule();
  EXPECT_EQ(loop.Size(), 1u);
}

TEST(CoalescedTaskTest, RequestDuringTheRunCausesAnotherRun) {
  FakeLoop loop;
  int runs = 0;
  CoalescedTask* self = nullptr;
  CoalescedTask task(loop.Poster(), [&] {
    if (++runs == 1) {
      self->Schedule();
      self->Schedule();
    }
  });
  self = &task;
  task.Schedule();
  loop.RunOne();
  ASSERT_EQ(loop.Size(), 1u);
  loop.RunOne();
  EXPECT_EQ(runs, 2);
  EXPECT_EQ(loop.Size(), 0u);
}

// A view tree without a UI toolkit.
struct FakeView {
  std::string name;
  std::string id;
  bool focusable = false;
  std::vector<std::shared_ptr<FakeView>> children;
  FakeView* parent = nullptr;
};
using ViewPtr = std::shared_ptr<FakeView>;

ViewPtr View(std::string name, std::vector<ViewPtr> children = {}) {
  auto view = std::make_shared<FakeView>();
  view->name = std::move(name);
  view->children = std::move(children);
  for (auto& child : view->children) child->parent = view.get();
  return view;
}

ViewPtr Button(std::string name) {
  auto view = View(std::move(name));
  view->focusable = true;
  return view;
}

ViewPtr Annotated(std::string id, std::vector<ViewPtr> children) {
  auto view = View("", std::move(children));
  view->id = std::move(id);
  return view;
}

class FakeTree {
 public:
  using Node = FakeView*;

  explicit FakeTree(ViewPtr root) : root_(std::move(root)) {}

  // Destroys every view, like RefreshContent() does.
  void Rebuild(ViewPtr root) {
    focused_ = nullptr;
    root_ = std::move(root);
  }

  Node Root() { return root_.get(); }
  Node Focused() { return focused_; }
  Node Parent(Node view) { return view->parent; }
  size_t ChildCount(Node view) { return view->children.size(); }
  Node ChildAt(Node view, size_t i) { return view->children[i].get(); }
  std::string Name(Node view) { return view->name; }
  std::string AnnotatedId(Node view) { return view->id; }
  Node FindAnnotated(const std::string& id) {
    return Find(root_.get(), [&](Node view) { return view->id == id; });
  }
  bool Focus(Node view) {
    Node target = Find(view, [](Node v) { return v->focusable; });
    if (target != nullptr) focused_ = target;
    return target != nullptr;
  }

  void FocusByName(const std::string& name) {
    focused_ = Find(root_.get(), [&](Node view) { return view->name == name; });
    ASSERT_NE(focused_, nullptr);
  }
  std::string FocusedName() { return focused_ ? focused_->name : "(none)"; }

 private:
  static Node Find(Node view, const std::function<bool(Node)>& match) {
    if (match(view)) return view;
    for (auto& child : view->children) {
      if (Node found = Find(child.get(), match)) return found;
    }
    return nullptr;
  }

  ViewPtr root_;
  Node focused_ = nullptr;
};

TEST(FocusPathTest, RebuiltViewWithTheSameNameGetsTheFocusBack) {
  const auto build = [] {
    return View("root", {Annotated("app.tabs", {Button("A"), Button("B")})});
  };
  FakeTree tree(build());
  tree.FocusByName("B");
  const FocusPath path = CaptureFocus(tree);
  tree.Rebuild(build());
  EXPECT_TRUE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.FocusedName(), "B");
}

TEST(FocusPathTest, AnnotatedViewIsFoundWhereItMovedTo) {
  FakeTree tree(View("root", {Annotated("app.list", {Button("x")}),
                              Annotated("app.tabs", {Button("x")})}));
  tree.Focus(tree.FindAnnotated("app.tabs"));
  const FocusPath path = CaptureFocus(tree);
  auto tabs = Annotated("app.tabs", {Button("x")});
  FakeView* expected = tabs->children[0].get();
  tree.Rebuild(View(
      "root", {View("banner", {tabs}), Annotated("app.list", {Button("x")})}));
  EXPECT_TRUE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.Focused(), expected);
}

TEST(FocusPathTest, ReorderedSiblingsAreMatchedByName) {
  FakeTree tree(View("root", {Button("A"), Button("B"), Button("C")}));
  tree.FocusByName("C");
  const FocusPath path = CaptureFocus(tree);
  tree.Rebuild(View("root", {Button("C"), Button("A"), Button("B")}));
  EXPECT_TRUE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.FocusedName(), "C");
}

// A pill that toggles is rebuilt with another label at the same place.
TEST(FocusPathTest, RenamedViewIsMatchedByPosition) {
  FakeTree tree(View("root", {Button("Mute"), Button("Turn Off")}));
  tree.FocusByName("Turn Off");
  const FocusPath path = CaptureFocus(tree);
  tree.Rebuild(View("root", {Button("Mute"), Button("Turn On")}));
  EXPECT_TRUE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.FocusedName(), "Turn On");
}

TEST(FocusPathTest, RemovedViewLeavesTheFocusNearby) {
  FakeTree tree(View(
      "root", {Button("menu"), Annotated("app.list", {Button("1"), Button("2"),
                                                      Button("3")})}));
  tree.FocusByName("3");
  const FocusPath path = CaptureFocus(tree);
  tree.Rebuild(View(
      "root",
      {Button("menu"), Annotated("app.list", {Button("1"), Button("2")})}));
  EXPECT_TRUE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.FocusedName(), "2");

  // Nothing focusable is left in the list: an ancestor offers another view.
  tree.Rebuild(View("root", {Button("menu"), Annotated("app.list", {})}));
  EXPECT_TRUE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.FocusedName(), "menu");
}

TEST(FocusPathTest, FocusThatSurvivedOrNeverExistedIsLeftAlone) {
  FakeTree tree(View("root", {Button("A"), Button("B")}));
  const FocusPath none = CaptureFocus(tree);
  EXPECT_TRUE(none.empty());
  EXPECT_FALSE(RestoreFocus(tree, none));
  EXPECT_EQ(tree.FocusedName(), "(none)");

  tree.FocusByName("A");
  const FocusPath path = CaptureFocus(tree);
  EXPECT_EQ(path.size(), 1u);
  tree.FocusByName("B");  // The app moved the focus while it refreshed.
  EXPECT_FALSE(RestoreFocus(tree, path));
  EXPECT_EQ(tree.FocusedName(), "B");
}

}  // namespace
}  // namespace action_common
