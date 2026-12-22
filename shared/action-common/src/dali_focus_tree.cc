#include "dali_focus_tree.h"

#include <dali-ui-foundation/public-api/views/view.h>

#include <algorithm>
#include <cstdint>

namespace action_common {

Dali::Actor DaliFocusTree::Focused() {
  return focus_manager_.GetCurrentFocusView(window_);
}

Dali::Actor DaliFocusTree::ChildAt(Dali::Actor actor, size_t index) {
  return actor.GetChildAt(static_cast<uint32_t>(index));
}

std::string DaliFocusTree::Name(Dali::Actor actor) {
  const auto name =
      actor.GetProperty<Dali::String>(Dali::Actor::Property::NAME);
  return name.Empty() ? std::string() : std::string(name.CStr());
}

std::string DaliFocusTree::AnnotatedId(Dali::Actor actor) {
  const auto it =
      std::find_if(annotated_.begin(), annotated_.end(),
                   [&](const auto& entry) { return entry.second == actor; });
  return it == annotated_.end() ? std::string() : it->first;
}

Dali::Actor DaliFocusTree::FindAnnotated(const std::string& id) {
  const auto it = annotated_.find(id);
  const bool shown =
      it != annotated_.end() && it->second && it->second.IsOnSceneVisible();
  return shown ? it->second : Dali::Actor();
}

bool DaliFocusTree::Focus(Dali::Actor actor) {
  const auto view = Dali::Ui::View::DownCast(actor);
  // SetCurrentFocusView() is exact; RequestFocus() tries the descendants.
  return view && (focus_manager_.SetCurrentFocusView(view) ||
                  focus_manager_.RequestFocus(view));
}

}  // namespace action_common
