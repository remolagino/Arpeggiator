#include <Arduino.h>
#include "pins.h"

// ============================================================================
// Étape 0 : Test de base (Boot ESP32-S3-Zero, USB-C CDC, PSRAM et 3 LEDs)
// ============================================================================

namespace {
constexpr uint32_t LED_STEP_INTERVAL_MS = 400;
constexpr uint8_t STATUS_LEDS[] = { PIN_LED_TEMPO, PIN_LED_REC_HOLD, PIN_LED_PLAY };
constexpr size_t NUM_STATUS_LEDS = sizeof(STATUS_LEDS) / sizeof(STATUS_LEDS[0]);

uint32_t lastStepMs = 0;
size_t activeLedIndex = 0;
}  // namespace

void setup() {
    Serial.begin(115200);

    for (size_t i = 0; i < NUM_STATUS_LEDS; ++i) {
        pinMode(STATUS_LEDS[i], OUTPUT);
        digitalWrite(STATUS_LEDS[i], LOW);
    }

    // Attente brève non-bloquante pour laisser le port USB CDC s'énumérer
    const uint32_t startMs = millis();
    while (!Serial && (millis() - startMs < 2000)) {
        // attente passive
    }

    Serial.println();
    Serial.println(F("=== Arpeggiator / Sequencer ESP32-S3-Zero ==="));
    Serial.printf("Chip: %s (rev %d)\n", ESP.getChipModel(), ESP.getChipRevision());
    Serial.printf("CPU Freq: %u MHz\n", ESP.getCpuFreqMHz());
    Serial.printf("Flash: %u Ko\n", ESP.getFlashChipSize() / 1024);
    Serial.printf("PSRAM: %s (%u Ko)\n",
                  psramFound() ? "OK" : "NON DETECTEE",
                  ESP.getPsramSize() / 1024);
    Serial.println(F("Test chenillard LEDs (TEMPO -> REC/HOLD -> PLAY)..."));
}

void loop() {
    const uint32_t now = millis();
    if (now - lastStepMs >= LED_STEP_INTERVAL_MS) {
        lastStepMs = now;

        for (size_t i = 0; i < NUM_STATUS_LEDS; ++i) {
            digitalWrite(STATUS_LEDS[i], (i == activeLedIndex) ? HIGH : LOW);
        }

        activeLedIndex = (activeLedIndex + 1) % NUM_STATUS_LEDS;
    }
}
