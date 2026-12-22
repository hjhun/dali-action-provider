#pragma once

#include <dali/public-api/actors/actor.h>

#include "action_common/annotated_view_registry.h"

namespace action_common {

// Reads bounds from the last rendered layout of actor and focus from the
// FocusManager. An empty or invisible actor has empty bounds and no focus.
// The reader holds an actor handle: see AnnotatedViewRegistry for threads.
ViewStateReader MakeViewStateReader(Dali::Actor actor);

}  // namespace action_common
