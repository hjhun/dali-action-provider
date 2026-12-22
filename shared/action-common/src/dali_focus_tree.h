#pragma once

#include <dali-ui-foundation/public-api/focus-manager/focus-manager.h>
#include <dali/public-api/actors/actor.h>
#include <dali/public-api/actors/layer.h>
#include <dali/public-api/adaptor-framework/window.h>

#include <map>
#include <string>

namespace action_common {

// Id and actor of every annotated view on the screen.
using AnnotatedActors = std::map<std::string, Dali::Actor>;

// The actors of a window as the view tree of focus_path.h.
class DaliFocusTree {
 public:
  DaliFocusTree(Dali::Window window, const AnnotatedActors& annotated)
      : window_(window),
        annotated_(annotated),
        focus_manager_(Dali::Ui::FocusManager::Get()) {}

  Dali::Actor Root() { return window_.GetRootLayer(); }
  Dali::Actor Focused();
  Dali::Actor Parent(Dali::Actor actor) { return actor.GetParent(); }
  size_t ChildCount(Dali::Actor actor) { return actor.GetChildCount(); }
  Dali::Actor ChildAt(Dali::Actor actor, size_t index);
  std::string Name(Dali::Actor actor);
  std::string AnnotatedId(Dali::Actor actor);
  Dali::Actor FindAnnotated(const std::string& id);
  bool Focus(Dali::Actor actor);

 private:
  Dali::Window window_;
  const AnnotatedActors& annotated_;
  Dali::Ui::FocusManager focus_manager_;
};

}  // namespace action_common
