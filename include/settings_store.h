#pragma once

#include <Arduino.h>
#include <Preferences.h>
#include "app_types.h"

// ============================================================================
// Persistent NVS Settings (ESP32 Preferences)
// ============================================================================

struct AppSettings {
    uint8_t midiInChannel      = 0;  // 0 = ALL (Omni), 1..16
    uint8_t midiOutChannel     = 1;  // 1..16
    ClockMode clockMode        = ClockMode::INT;
    LaunchQuantize launchQuant = LaunchQuantize::NEXT_BAR;
};

class SettingsStore {
public:
    void load(AppSettings& out) {
        prefs_.begin("arpg", true);
        const uint8_t savedIn   = prefs_.getUChar("inCh", 0);
        const uint8_t savedOut  = prefs_.getUChar("outCh", 1);
        const uint8_t savedClk  = prefs_.getUChar("clk", 0);
        const uint8_t savedLnch = prefs_.getUChar(
            "lnch", static_cast<uint8_t>(LaunchQuantize::NEXT_BAR));
        prefs_.end();

        out.midiInChannel  = (savedIn <= 16) ? savedIn : 0;
        out.midiOutChannel = (savedOut >= 1 && savedOut <= 16) ? savedOut : 1;
        out.clockMode      = (savedClk < static_cast<uint8_t>(ClockMode::COUNT))
                                 ? static_cast<ClockMode>(savedClk)
                                 : ClockMode::INT;
        out.launchQuant    = (savedLnch < static_cast<uint8_t>(LaunchQuantize::COUNT))
                                 ? static_cast<LaunchQuantize>(savedLnch)
                                 : LaunchQuantize::NEXT_BAR;
    }

    void save(const AppSettings& cfg) {
        prefs_.begin("arpg", false);
        prefs_.putUChar("inCh", cfg.midiInChannel);
        prefs_.putUChar("outCh", cfg.midiOutChannel);
        prefs_.putUChar("clk", static_cast<uint8_t>(cfg.clockMode));
        prefs_.putUChar("lnch", static_cast<uint8_t>(cfg.launchQuant));
        prefs_.end();
    }

private:
    Preferences prefs_;
};
