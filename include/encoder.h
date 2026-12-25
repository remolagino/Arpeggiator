#pragma once

#include <Arduino.h>

// ============================================================================
// EC11 Rotary Encoder (Gray-code quadrature ISR, 4 transitions per detent)
// ============================================================================

class RotaryEncoder {
public:
    void begin(uint8_t pinA, uint8_t pinB,
               bool useInternalPullup = true,
               bool invertDirection = false);
    int32_t consumeDetents();

private:
    static void IRAM_ATTR isrTrampoline();
    void IRAM_ATTR handleEdge();

    uint8_t pinA_ = 0;
    uint8_t pinB_ = 0;
    portMUX_TYPE mux_ = portMUX_INITIALIZER_UNLOCKED;
    volatile int32_t quarterSteps_ = 0;
    volatile uint8_t prevState_ = 0;
};
