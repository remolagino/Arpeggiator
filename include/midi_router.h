#pragma once

#include <Arduino.h>
#include "app_context.h"
#include "led_controller.h"

// ============================================================================
// MIDI Input Router (Clock/RT, Test Monitor, Pitch Bend/CC, ARP/SEQ Notes)
// ============================================================================

void pollAndRouteMidiInput(AppContext& ctx, LedController& leds, uint32_t nowUs);
