#include <Arduino.h>

#include "app_context.h"
#include "led_controller.h"
#include "ui_presenter.h"
#include "clock_manager.h"
#include "midi_router.h"
#include "menu_controller.h"

// ============================================================================
// ESP32-S3 MIDI Arpeggiator / Sequencer — Minimal Core 1 Entry Point
// ============================================================================

namespace {
AppContext    app;
LedController leds;

void initEngines() {
    const uint8_t tps = divisionToTicks(app.clockDiv);

    app.arp.setBpm(app.bpm);
    app.arp.setGatePercent(app.gatePercent);
    app.arp.setSwingPercent(app.swingPercent);
    app.arp.setTicksPerStep(tps);
    app.arp.setChordQuantizeMode(static_cast<uint8_t>(app.settings.launchQuant));
    app.arp.setOutputChannel(app.settings.midiOutChannel, app.midi);
    app.arp.setDirection(app.arpDirection);

    app.seq.setBpm(app.bpm);
    app.seq.setGatePercent(app.gatePercent);
    app.seq.setSwingPercent(app.swingPercent);
    app.seq.setTicksPerStep(tps);
    app.seq.setFixedLength(seqLengthSteps(app.seqLengthMode, app.clockDiv));
    app.seq.setOutputChannel(app.settings.midiOutChannel, app.midi);

    app.testArp.setBpm(app.bpm);
    app.testArp.setGatePercent(app.gatePercent);
    app.testArp.setSwingPercent(app.swingPercent);
    app.testArp.setTicksPerStep(tps);
    app.testArp.setOutputChannel(app.settings.midiOutChannel, app.midi);
    app.testArp.setDirection(ArpDirection::UP_DOWN_INCL);
    app.testArp.loadFixedNotes(TEST_ARP_NOTES, TEST_ARP_COUNT, 100);
    app.testArp.setPlaying(false, app.midi, micros());
}
}  // namespace

void setup() {
    app.midi.begin();
    Serial.begin(115200);

    const uint32_t startMs = millis();
    while (!Serial && (millis() - startMs < 2000)) {
        // Wait briefly for USB CDC enumeration
    }

    app.settingsStore.load(app.settings);

    app.btnEnc.begin();
    app.btnRec.begin();
    app.btnPlay.begin();
    app.btnRest.begin();
    app.encoder.begin(ACTIVE_ENC_A, ACTIVE_ENC_B, ACTIVE_ENC_PULLUP, ACTIVE_ENC_INVERT);
    leds.begin();

    initEngines();
    leds.syncStatus(app);

    app.clock.nextMasterTickUs = micros();
    app.lastUiActivityMs       = millis();

    app.oled.begin(ACTIVE_OLED_SDA, ACTIVE_OLED_SCL, OLED_FAST_I2C_HZ);
    pushUiSnapshot(app);
}

void loop() {
    const uint32_t nowUs = micros();
    const uint32_t nowMs = millis();

    pollAndRouteMidiInput(app, leds, nowUs);
    updateClockAndEngines(app, leds, nowUs);
    leds.updateArmedBlink(app, nowMs);
    updateControlsAndMenu(app, leds, nowMs, nowUs);

    if (app.uiDirty && app.oled.isReady()) {
        pushUiSnapshot(app);
    }
}
