#include "action_common/view_state_reader.h"

#include <dali-ui-foundation/public-api/focus-manager/focus-manager.h>
#include <dali-ui-foundation/public-api/views/view.h>
#include <dali/public-api/adaptor-framework/window.h>

#include <cmath>
#include <optional>

namespace action_common {
namespace {

std::optional<int> FocusDistance(Dali::Actor actor) {
  auto focus_manager = Dali::Ui::FocusManager::Get();
  if (!focus_manager) return std::nullopt;
  int distance = 0;
  for (Dali::Actor view = focus_manager.GetCurrentFocusView(); view;
       view = view.GetParent()) {
    if (view == actor) return distance;
    ++distance;
  }
  return std::nullopt;
}

LiveViewState ReadViewState(Dali::Actor actor) {
  LiveViewState state;
  if (!actor || !actor.IsOnSceneVisible()) return state;

  // DALi "screen" coordinates are relative to the window.
  const auto bounds = actor.CalculateCurrentScreenBounds();
  state.window_bounds = {static_cast<int>(std::lround(bounds.x)),
                         static_cast<int>(std::lround(bounds.y)),
                         static_cast<int>(std::lround(bounds.width)),
                         static_cast<int>(std::lround(bounds.height))};
  state.screen_bounds = state.window_bounds;
  if (auto window = Dali::Window::Get(actor)) {
    const auto position = window.GetPositionSize();
    state.screen_bounds.x += position.x;
    state.screen_bounds.y += position.y;
  }
  state.focus_distance = FocusDistance(actor);
  return state;
}

}  // namespace

ViewStateReader MakeViewStateReader(Dali::Actor actor) {
  return [actor] { return ReadViewState(actor); };
}

}  // namespace action_common
