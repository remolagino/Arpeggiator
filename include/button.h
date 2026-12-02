#pragma once

#include <Arduino.h>

// Non-blocking software-debounced Active-LOW button (INPUT_PULLUP to GND).
// Tracks debounced state, press edge, release edge, short press, and long press.
class Button {
public:
    explicit Button(uint8_t pin, uint32_t debounceMs = 35, uint32_t longPressMs = 800)
        : pin_(pin), debounceMs_(debounceMs), longPressMs_(longPressMs) {}

    void begin() {
        pinMode(pin_, INPUT_PULLUP);
        const bool initial = (digitalRead(pin_) == LOW);
        rawPressed_ = initial;
        stablePressed_ = initial;
        lastDebounceMs_ = millis();
    }

    void update(uint32_t nowMs) {
        justPressed_ = false;
        justReleased_ = false;
        justShortPressed_ = false;
        justLongPressed_ = false;

        const bool raw = (digitalRead(pin_) == LOW);
        if (raw != rawPressed_) {
            rawPressed_ = raw;
            lastDebounceMs_ = nowMs;
        }

        if ((nowMs - lastDebounceMs_) >= debounceMs_ && rawPressed_ != stablePressed_) {
            stablePressed_ = rawPressed_;
            if (stablePressed_) {
                justPressed_ = true;
                pressStartMs_ = nowMs;
                longPressFired_ = false;
            } else {
                justReleased_ = true;
                if (!longPressFired_) {
                    justShortPressed_ = true;
                }
            }
        }

        if (stablePressed_ && !longPressFired_ && (nowMs - pressStartMs_) >= longPressMs_) {
            longPressFired_ = true;
            justLongPressed_ = true;
        }
    }

    bool isPressed() const { return stablePressed_; }
    bool wasPressed() const { return justPressed_; }
    bool wasReleased() const { return justReleased_; }
    bool wasShortPressed() const { return justShortPressed_; }
    bool wasLongPressed() const { return justLongPressed_; }

private:
    uint8_t pin_;
    uint32_t debounceMs_;
    uint32_t longPressMs_;

    bool rawPressed_ = false;
    bool stablePressed_ = false;
    bool longPressFired_ = false;
    uint32_t lastDebounceMs_ = 0;
    uint32_t pressStartMs_ = 0;

    bool justPressed_ = false;
    bool justReleased_ = false;
    bool justShortPressed_ = false;
    bool justLongPressed_ = false;
};
