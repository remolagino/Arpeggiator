#pragma once

#include <Arduino.h>
#include "app_context.h"
#include "led_controller.h"

// ============================================================================
// Menu Navigation, Encoder Parameter Editing & Performance Switch Controller
// ============================================================================

void updateControlsAndMenu(AppContext& ctx, LedController& leds,
                           uint32_t nowMs, uint32_t nowUs);
