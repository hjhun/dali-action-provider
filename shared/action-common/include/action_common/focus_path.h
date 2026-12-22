#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace action_common {

// One step from a view to its child on the way to the focused view.
struct FocusStep {
  size_t index = 0;          // Among the children of the parent.
  std::string name;          // Actor name, often empty.
  std::string annotated_id;  // Empty when the view is not annotated.
};

// The way from the root of a view tree down to the focused view. It holds no
// views, so it can find the counterpart of the focused view after the views
// were destroyed and built again.
using FocusPath = std::vector<FocusStep>;

// Tree is the view tree of a UI toolkit:
//   Node                      handle; false in a condition when empty
//   Node Root(), Focused()
//   Node Parent(Node), ChildAt(Node, size_t); size_t ChildCount(Node)
//   std::string Name(Node), AnnotatedId(Node)
//   Node FindAnnotated(std::string)   empty when it is not in the tree
//   bool Focus(Node)          the view or, failing that, a descendant of it
template <typename Tree>
FocusPath CaptureFocus(Tree& tree) {
  FocusPath path;
  auto view = tree.Focused();
  if (!view) return path;
  for (auto parent = tree.Parent(view); parent; parent = tree.Parent(view)) {
    FocusStep step;
    const size_t count = tree.ChildCount(parent);
    while (step.index < count && !(tree.ChildAt(parent, step.index) == view)) {
      ++step.index;
    }
    step.name = tree.Name(view);
    step.annotated_id = tree.AnnotatedId(view);
    path.push_back(std::move(step));
    view = parent;
  }
  std::reverse(path.begin(), path.end());
  return path;
}

// The child that step describes: by name if there is one, by position
// otherwise. Empty when parent has no children.
template <typename Tree>
auto FollowFocusStep(Tree& tree, decltype(tree.Root()) parent,
                     const FocusStep& step) -> decltype(tree.Root()) {
  const size_t count = tree.ChildCount(parent);
  if (count == 0) return {};
  const auto at_index =
      tree.ChildAt(parent, std::min<size_t>(step.index, count - 1));
  if (step.name.empty() || tree.Name(at_index) == step.name) return at_index;
  for (size_t i = 0; i < count; ++i) {
    const auto child = tree.ChildAt(parent, i);
    if (tree.Name(child) == step.name) return child;
  }
  return at_index;
}

// Focuses the view at path, or the closest one that can take the focus. Does
// nothing when there was no focus or a view has it now. Returns true when it
// moved the focus.
template <typename Tree>
bool RestoreFocus(Tree& tree, const FocusPath& path) {
  if (path.empty() || tree.Focused()) return false;

  // Annotated ids are stable, so start below the innermost one still shown.
  using Node = decltype(tree.Root());
  std::vector<Node> views{tree.Root()};
  size_t next = 0;
  for (size_t i = path.size(); i-- > 0;) {
    if (path[i].annotated_id.empty()) continue;
    if (const Node view = tree.FindAnnotated(path[i].annotated_id)) {
      views.push_back(view);
      next = i + 1;
      break;
    }
  }
  for (; next < path.size(); ++next) {
    const Node child = FollowFocusStep(tree, views.back(), path[next]);
    if (!child) break;
    views.push_back(child);
  }

  for (auto view = views.rbegin(); view != views.rend(); ++view) {
    if (*view && tree.Focus(*view)) return true;
  }
  return false;
}

}  // namespace action_common
