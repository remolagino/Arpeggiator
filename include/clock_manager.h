#pragma once

#include <Arduino.h>
#include "app_context.h"
#include "led_controller.h"

// ============================================================================
// Master & External 24 PPQN Clock Manager (INT / INT_MASTER / EXT_MIDI)
// ============================================================================

void handleExternalClockTick(AppContext& ctx, LedController& leds, uint32_t nowUs);
void handleExternalTransport(AppContext& ctx, LedController& leds,
                             MidiMessage::Type type, uint32_t nowUs);
void updateClockAndEngines(AppContext& ctx, LedController& leds, uint32_t nowUs);
