#pragma once

#include <Arduino.h>

#include "pins.h"
#include "app_types.h"
#include "button.h"
#include "encoder.h"
#include "midi_transport.h"
#include "passthru_tracker.h"
#include "settings_store.h"
#include "arpeggiator.h"
#include "sequencer.h"
#include "oled_ui.h"

// ============================================================================
// Shared Application Context (explicitly passed to modules — no hidden globals)
// ============================================================================

struct ClockState {
    uint32_t lastExtTickUs    = 0;
    uint32_t lastExtQuarterUs = 0;
    uint32_t smoothQuarterUs  = 500000UL;
    uint16_t extMeasuredBpm   = 0;
    uint8_t  extTickCount     = 0;
    uint8_t  extBarBeat       = 0;
    uint8_t  intBarBeat       = 0;
    bool     extClockActive   = false;
    bool     extQuarterValid  = false;
    bool     extSwingPending  = false;
    uint32_t extSwingFireUs   = 0;
    uint32_t extSwingStepUs   = 125000UL;

    uint32_t nextMasterTickUs = 0;
    uint8_t  masterTickCount  = 0;
};

struct TestViewState {
    char    hwMain[16]     = "READY";
    char    hwSub[22]      = "HOLD ENC TO EXIT";
    int32_t encCounter     = 0;
    char    midiInMain[16] = "WAIT...";
    char    midiInSub[22]  = "SEND MIDI NOTES";
    int16_t outLastNote    = -1;
};

struct AppContext {
    // Hardware & engine instances
    MidiTransport   midi;
    PassThruTracker passThru;
    SettingsStore   settingsStore;
    OledUi          oled;
    RotaryEncoder   encoder;

    Arpeggiator     arp;
    Arpeggiator     testArp;
    StepSequencer   seq;

    Button btnEnc{ACTIVE_ENC_SW, DEBOUNCE_MS, LONG_PRESS_MS};
    Button btnRec{ACTIVE_REC_SW, DEBOUNCE_MS, 1000};
    Button btnPlay{ACTIVE_PLAY_STOP_SW, DEBOUNCE_MS, LONG_PRESS_MS};
    Button btnRest{ACTIVE_REST_TIE_SW, DEBOUNCE_MS, LONG_PRESS_MS};

    // Persistent & performance state
    AppSettings   settings;
    UiScreen      currentScreen    = UiScreen::UI_GATE;
    DeviceMode    currentMode      = DeviceMode::ARP;
    ArpDirection  arpDirection     = ArpDirection::UP;
    SeqLengthMode seqLengthMode    = SeqLengthMode::LOOP;
    ClockDivision clockDiv         = ClockDivision::DIV_1_8;

    uint8_t       gatePercent      = 75;
    uint16_t      bpm              = 120;
    uint8_t       swingPercent     = 50;

    bool          uiDirty          = true;
    UiAnim        pendingAnim      = UiAnim::NONE;
    uint32_t      lastUiActivityMs = 0;
    int32_t       menuDetentAccum  = 0;
    bool          sysSelectIsTest  = false;
    bool          launchArmed      = false;

    ClockState    clock;
    TestViewState testView;

    void markUiDirty(UiAnim anim = UiAnim::NONE) {
        uiDirty = true;
        if (anim != UiAnim::NONE) {
            pendingAnim = anim;
        }
    }
};
