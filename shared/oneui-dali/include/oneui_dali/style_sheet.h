#pragma once

#include "oneui_dali/tokens.h"

#ifdef ONEUI_DALI_WITH_DALI
#include <dali-ui-components/public-api/components-ui-config.h>
#endif

namespace oneui_dali {

// Returns the active One UI tokens used by stateless UiStyleSheet creator
// hooks.
const OneUiTokens& ActiveTokens();
void SetActiveTheme(OneUiTheme theme);

#ifdef ONEUI_DALI_WITH_DALI
// Overrides dali-ui-components DefaultKey() style entries with Samsung One UI
// tokens. Must be called BEFORE config.Apply().
void ApplyOneUiStyleSheet(Dali::Ui::Components::UiConfig& config,
                          OneUiTheme theme = OneUiTheme::kLight);
#endif

}  // namespace oneui_dali
