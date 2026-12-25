#pragma once

#include <Arduino.h>
#include "arpeggiator.h"

// ============================================================================
// Shared UI / Application Types, Constants & Formatting Helpers
// ============================================================================

constexpr uint32_t DEBOUNCE_MS        = 35;
constexpr uint32_t LONG_PRESS_MS      = 800;
constexpr uint32_t UI_AUTORETURN_MS   = 2500;
constexpr uint32_t TEMPO_LED_PULSE_US = 10000UL;   // 10 ms crisp tick on beats 2, 3, 4
constexpr uint32_t TEMPO_LED_BEAT1_US = 85000UL;   // 85 ms strong accent pulse on Beat 1
constexpr uint32_t OLED_FAST_I2C_HZ   = 800000UL;  // 800 kHz I2C on Core 0 (~65+ FPS)

constexpr uint8_t  GATE_MIN           = 10;
constexpr uint8_t  GATE_MAX           = 100;
constexpr uint8_t  GATE_STEP          = 5;

constexpr uint16_t BPM_MIN            = 40;
constexpr uint16_t BPM_MAX            = 240;

constexpr uint8_t  SWING_MIN          = 50;  // 50% = straight
constexpr uint8_t  SWING_MAX          = 75;  // 75% = hard dotted-16th swing

// Built-in TEST -> MIDI OUT arpeggio: C4, E4, G4, C5, D5 (do, mi, sol, do, ré)
constexpr uint8_t TEST_ARP_NOTES[]    = { 60, 64, 67, 72, 74 };
constexpr uint8_t TEST_ARP_COUNT      = sizeof(TEST_ARP_NOTES) / sizeof(TEST_ARP_NOTES[0]);

enum class UiScreen : uint8_t {
    // Normal performance menu (auto-returns to UI_GATE after 2500 ms)
    UI_GATE,
    UI_BPM,
    UI_RATE,
    UI_SWING,
    UI_ARP_DIR,
    UI_SEQ_LEN,
    UI_MODE_SELECT,

    // System menu (entered/exited via long-press ENC_SW, no auto-timeout)
    UI_SYS_SELECT,
    UI_SET_MIDI_IN,
    UI_SET_MIDI_OUT,
    UI_SET_CLOCK,
    UI_SET_LAUNCH,
    UI_TEST_HW,
    UI_TEST_MIDI_IN,
    UI_TEST_MIDI_OUT
};

inline bool isSystemScreen(UiScreen s) {
    return s >= UiScreen::UI_SYS_SELECT;
}

enum class UiAnim : uint8_t {
    NONE,
    SLIDE_UP,     // Long-press ENC_SW entering System menu
    SLIDE_DOWN,   // Long-press ENC_SW exiting System menu
    SLIDE_LEFT,   // Short-click ENC_SW to next sibling screen
    SLIDE_RIGHT   // Auto-return back to Gate %
};

struct UiSnapshot {
    char statusLeft[18]  = "";
    char statusRight[12] = "";
    char title[22]       = "";
    char main[18]        = "";
    char sub[22]         = "";
    uint8_t mainSize     = 3;
    int16_t gateBar      = -1;  // -1 = none, 0..100 = Gate % progress bar
};

enum class DeviceMode : uint8_t {
    ARP,
    SEQ
};

enum class ClockMode : uint8_t {
    INT,         // Internal clock only (no MIDI clock output)
    INT_MASTER,  // Internal 24 PPQN Master Clock (sends 0xF8 + Start/Stop)
    EXT_MIDI,    // Slave to external 24 PPQN MIDI clock
    COUNT
};

enum class LaunchQuantize : uint8_t {
    INSTANT,
    NEXT_BEAT,
    NEXT_BAR,
    COUNT
};

enum class ClockDivision : uint8_t {
    DIV_1_4,
    DIV_1_8,
    DIV_1_8T,
    DIV_1_16,
    DIV_1_16T,
    DIV_1_32,
    COUNT
};

enum class SeqLengthMode : uint8_t {
    LOOP,      // Free length: loops on recorded step count (1..64)
    STEPS_8,   // 8 steps (straight) / 6 steps (triplet)
    STEPS_16,  // 16 steps (straight) / 12 steps (triplet)
    STEPS_32,  // 32 steps (straight) / 24 steps (triplet)
    STEPS_64,  // 64 steps (straight) / 48 steps (triplet)
    COUNT
};

inline const char* clockModeToString(ClockMode m) {
    switch (m) {
        case ClockMode::INT:        return "INTERNAL";
        case ClockMode::INT_MASTER: return "INT MASTER";
        case ClockMode::EXT_MIDI:   return "EXT MIDI";
        default:                    return "INTERNAL";
    }
}

inline const char* launchQuantizeToString(LaunchQuantize q) {
    switch (q) {
        case LaunchQuantize::INSTANT:   return "INSTANT";
        case LaunchQuantize::NEXT_BEAT: return "NEXT BEAT";
        case LaunchQuantize::NEXT_BAR:  return "NEXT BAR";
        default:                        return "NEXT BAR";
    }
}

inline uint8_t divisionToTicks(ClockDivision div) {
    switch (div) {
        case ClockDivision::DIV_1_4:   return 24;
        case ClockDivision::DIV_1_8:   return 12;
        case ClockDivision::DIV_1_8T:  return 8;
        case ClockDivision::DIV_1_16:  return 6;
        case ClockDivision::DIV_1_16T: return 4;
        case ClockDivision::DIV_1_32:  return 3;
        default:                       return 12;
    }
}

inline const char* divisionToString(ClockDivision div) {
    switch (div) {
        case ClockDivision::DIV_1_4:   return "1/4";
        case ClockDivision::DIV_1_8:   return "1/8";
        case ClockDivision::DIV_1_8T:  return "1/8T";
        case ClockDivision::DIV_1_16:  return "1/16";
        case ClockDivision::DIV_1_16T: return "1/16T";
        case ClockDivision::DIV_1_32:  return "1/32";
        default:                       return "1/8";
    }
}

inline bool isTripletDivision(ClockDivision div) {
    return (div == ClockDivision::DIV_1_8T || div == ClockDivision::DIV_1_16T);
}

// Effective fixed step count (0 = free LOOP mode).
// Automatically adjusts straight (8/16/32/64) to triplet (6/12/24/48)
// so loops always wrap cleanly on a beat or 4/4 bar boundary.
inline uint8_t seqLengthSteps(SeqLengthMode mode, ClockDivision div) {
    const bool triplet = isTripletDivision(div);
    switch (mode) {
        case SeqLengthMode::STEPS_8:  return triplet ? 6  : 8;
        case SeqLengthMode::STEPS_16: return triplet ? 12 : 16;
        case SeqLengthMode::STEPS_32: return triplet ? 24 : 32;
        case SeqLengthMode::STEPS_64: return triplet ? 48 : 64;
        case SeqLengthMode::LOOP:
        default:                      return 0;
    }
}

inline void formatSeqLengthSub(SeqLengthMode mode, ClockDivision div,
                               char* buf, size_t bufSize) {
    const uint8_t steps = seqLengthSteps(mode, div);
    if (steps == 0) {
        snprintf(buf, bufSize, "FREE LENGTH");
        return;
    }

    const char* prefix = isTripletDivision(div) ? "3LET" : "STEPS";
    const uint16_t totalTicks = static_cast<uint16_t>(steps) * divisionToTicks(div);
    if ((totalTicks % 96U) == 0U) {
        const uint16_t bars = totalTicks / 96U;
        snprintf(buf, bufSize, "%s (%u %s)", prefix, bars, (bars == 1U) ? "BAR" : "BARS");
    } else if ((totalTicks % 24U) == 0U) {
        const uint16_t beats = totalTicks / 24U;
        snprintf(buf, bufSize, "%s (%u %s)", prefix, beats, (beats == 1U) ? "BEAT" : "BEATS");
    } else {
        snprintf(buf, bufSize, "%s", prefix);
    }
}

inline const char* arpDirMainLabel(ArpDirection dir) {
    switch (dir) {
        case ArpDirection::UP:           return "UP";
        case ArpDirection::DOWN:         return "DOWN";
        case ArpDirection::UP_DOWN_EXCL: return "UP/DOWN";
        case ArpDirection::UP_DOWN_INCL: return "UP/DOWN";
        case ArpDirection::DOWN_UP_EXCL: return "DOWN/UP";
        case ArpDirection::DOWN_UP_INCL: return "DOWN/UP";
        case ArpDirection::RANDOM:       return "RANDOM";
        default:                         return "UP";
    }
}

inline const char* arpDirSubLabel(ArpDirection dir) {
    switch (dir) {
        case ArpDirection::UP_DOWN_EXCL:
        case ArpDirection::DOWN_UP_EXCL: return "EXCLUSIVE";
        case ArpDirection::UP_DOWN_INCL:
        case ArpDirection::DOWN_UP_INCL: return "INCLUSIVE";
        default:                         return nullptr;
    }
}

inline const char* arpDirToLogString(ArpDirection dir) {
    switch (dir) {
        case ArpDirection::UP:           return "UP";
        case ArpDirection::DOWN:         return "DOWN";
        case ArpDirection::UP_DOWN_EXCL: return "UP/DOWN EXCLUSIVE";
        case ArpDirection::UP_DOWN_INCL: return "UP/DOWN INCLUSIVE";
        case ArpDirection::DOWN_UP_EXCL: return "DOWN/UP EXCLUSIVE";
        case ArpDirection::DOWN_UP_INCL: return "DOWN/UP INCLUSIVE";
        case ArpDirection::RANDOM:       return "RANDOM";
        default:                         return "UP";
    }
}
