#pragma once

#include "app_context.h"

// ============================================================================
// Pure UI Presenter (maps AppContext -> UiSnapshot for Core 0 OledUi)
// ============================================================================

void buildUiSnapshot(const AppContext& ctx, UiSnapshot& snap);
void pushUiSnapshot(AppContext& ctx);
