#pragma once

#include <Arduino.h>
#include "app_types.h"

// ============================================================================
// Core 0 Dedicated OLED Renderer & 2D Slide Animation Task (800 kHz I2C)
// ============================================================================

class OledUi {
public:
    void begin(uint8_t sdaPin, uint8_t sclPin, uint32_t i2cFreqHz = OLED_FAST_I2C_HZ);

    // Non-blocking ~1 us handoff from Core 1 to Core 0
    void push(const UiSnapshot& snap, UiAnim anim = UiAnim::NONE);

    bool isReady() const { return ready_; }

private:
    static void taskEntry(void* param);
    void runTask();

    void drawCenteredTextOffset(const char* text, int16_t y, uint8_t textSize,
                                int16_t dx = 0, int16_t dy = 0);
    void drawGateBarOffset(uint8_t percent, int16_t dx, int16_t dy);
    void drawStatusBar(const UiSnapshot& snap);
    void drawBlueZone(const UiSnapshot& snap, int16_t dx, int16_t dy);
    void renderStatic(const UiSnapshot& snap);

    uint8_t sdaPin_ = 0;
    uint8_t sclPin_ = 0;
    uint32_t i2cFreqHz_ = OLED_FAST_I2C_HZ;
    volatile bool ready_ = false;

    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    TaskHandle_t taskHandle_ = nullptr;
    UiSnapshot sharedSnap_;
    UiAnim sharedAnim_ = UiAnim::NONE;
};
