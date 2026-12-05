#pragma once

#include <Arduino.h>
#include "pins.h"
#include "app_context.h"

// ============================================================================
// Status & Tempo LED Controller (non-blocking Beat-1 accent + armed blink)
// ============================================================================

class LedController {
public:
    void begin() {
        pinMode(ACTIVE_LED_REC_HOLD, OUTPUT);
        pinMode(ACTIVE_LED_PLAY, OUTPUT);
        pinMode(ACTIVE_LED_TEMPO, OUTPUT);
        digitalWrite(ACTIVE_LED_REC_HOLD, LOW);
        digitalWrite(ACTIVE_LED_PLAY, LOW);
        digitalWrite(ACTIVE_LED_TEMPO, LOW);
    }

    void triggerTempoPulse(uint32_t nowUs, bool isBeatOne = false) {
        digitalWrite(ACTIVE_LED_TEMPO, HIGH);
        turnOnUs_   = nowUs;
        pulseDurUs_ = isBeatOne ? TEMPO_LED_BEAT1_US : TEMPO_LED_PULSE_US;
        tempoIsOn_  = true;
    }

    void updateTempoOff(uint32_t nowUs) {
        if (tempoIsOn_ && (nowUs - turnOnUs_) >= pulseDurUs_) {
            digitalWrite(ACTIVE_LED_TEMPO, LOW);
            tempoIsOn_ = false;
        }
    }

    void syncStatus(const AppContext& ctx) {
        if (ctx.currentScreen == UiScreen::UI_TEST_HW) {
            return;  // Driven directly by hardware test screen
        }
        if (ctx.currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
            digitalWrite(ACTIVE_LED_REC_HOLD, LOW);
            digitalWrite(ACTIVE_LED_PLAY, ctx.testArp.isPlaying() ? HIGH : LOW);
            return;
        }
        if (isSystemScreen(ctx.currentScreen)) {
            digitalWrite(ACTIVE_LED_REC_HOLD, LOW);
            digitalWrite(ACTIVE_LED_PLAY, LOW);
            return;
        }

        if (ctx.currentMode == DeviceMode::ARP) {
            digitalWrite(ACTIVE_LED_REC_HOLD, ctx.arp.isHoldEnabled() ? HIGH : LOW);
            digitalWrite(ACTIVE_LED_PLAY, ctx.arp.isPlaying() ? HIGH : LOW);
        } else {
            digitalWrite(ACTIVE_LED_REC_HOLD, ctx.seq.isRecording() ? HIGH : LOW);
            digitalWrite(ACTIVE_LED_PLAY, ctx.seq.isPlaying() ? HIGH : LOW);
        }
    }

    void updateArmedBlink(const AppContext& ctx, uint32_t nowMs) {
        if (ctx.launchArmed && !isSystemScreen(ctx.currentScreen)) {
            digitalWrite(ACTIVE_LED_PLAY, ((nowMs / 280U) & 1U) ? HIGH : LOW);
        }
    }

private:
    uint32_t turnOnUs_   = 0;
    uint32_t pulseDurUs_ = TEMPO_LED_PULSE_US;
    bool     tempoIsOn_  = false;
};
