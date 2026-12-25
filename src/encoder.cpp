#include "encoder.h"

namespace {
RotaryEncoder* activeEncoder = nullptr;

const DRAM_ATTR int8_t QUAD_TABLE[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};
}  // namespace

void RotaryEncoder::begin(uint8_t pinA, uint8_t pinB,
                          bool useInternalPullup,
                          bool invertDirection) {
    pinA_ = invertDirection ? pinB : pinA;
    pinB_ = invertDirection ? pinA : pinB;
    const uint8_t mode = useInternalPullup ? INPUT_PULLUP : INPUT;
    pinMode(pinA_, mode);
    pinMode(pinB_, mode);

    prevState_ = (static_cast<uint8_t>(digitalRead(pinA_)) << 1) |
                  static_cast<uint8_t>(digitalRead(pinB_));
    quarterSteps_ = 0;

    activeEncoder = this;
    attachInterrupt(digitalPinToInterrupt(pinA_), isrTrampoline, CHANGE);
    attachInterrupt(digitalPinToInterrupt(pinB_), isrTrampoline, CHANGE);
}

int32_t RotaryEncoder::consumeDetents() {
    int32_t detents = 0;
    portENTER_CRITICAL(&mux_);
    detents = quarterSteps_ / 4;
    quarterSteps_ %= 4;
    portEXIT_CRITICAL(&mux_);
    return detents;
}

void IRAM_ATTR RotaryEncoder::isrTrampoline() {
    if (activeEncoder != nullptr) {
        activeEncoder->handleEdge();
    }
}

void IRAM_ATTR RotaryEncoder::handleEdge() {
    const uint8_t curState = (static_cast<uint8_t>(digitalRead(pinA_)) << 1) |
                              static_cast<uint8_t>(digitalRead(pinB_));
    const uint8_t idx = (prevState_ << 2) | curState;
    prevState_ = curState;

    portENTER_CRITICAL_ISR(&mux_);
    quarterSteps_ += QUAD_TABLE[idx];
    portEXIT_CRITICAL_ISR(&mux_);
}
