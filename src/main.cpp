#include <Arduino.h>
#include <Wire.h>
#include <Preferences.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "pins.h"
#include "button.h"
#include "midi_transport.h"
#include "arpeggiator.h"
#include "sequencer.h"

// ============================================================================
// Gate-First UI + Arpeggiator + Settings & Test System Menus
// Temporary breadboard wiring (before PCB V1.0):
//   OLED SCL  = GPIO1, OLED SDA = GPIO2
//   ENC_SW    = GPIO3 (Active LOW to GND) -> short: next | long: Settings/Test
//   REC_SW    = GPIO4 (Active LOW to GND) -> HOLD in ARP mode
//   PLAY_SW   = GPIO5 (Active LOW to GND) -> PLAY / STOP
//   REST_SW   = GPIO6 (Active LOW to GND) -> REST / TIE (SEQ mode)
//   ENC_A     = GPIO7 (INPUT_PULLUP, common to GND)
//   ENC_B     = GPIO8 (INPUT_PULLUP, common to GND)
//   LED_PLAY  = GPIO9 (Active HIGH via 470 Ohm to GND)
//   LED_REC   = GPIO10 (Active HIGH via 470 Ohm to GND)
//   LED_TEMPO = GPIO11 (Active HIGH via 470 Ohm to GND)
// ============================================================================

namespace {
constexpr uint8_t TEST_OLED_SCL  = 1;
constexpr uint8_t TEST_OLED_SDA  = 2;
constexpr uint8_t TEST_ENC_SW    = 3;
constexpr uint8_t TEST_REC_SW    = 4;
constexpr uint8_t TEST_PLAY_SW   = 5;
constexpr uint8_t TEST_REST_SW   = 6;
constexpr uint8_t TEST_ENC_A     = 7;
constexpr uint8_t TEST_ENC_B     = 8;
constexpr uint8_t TEST_LED_PLAY  = 9;
constexpr uint8_t TEST_LED_REC   = 10;
constexpr uint8_t TEST_LED_TEMPO = 11;

constexpr uint32_t DEBOUNCE_MS            = 35;
constexpr uint32_t LONG_PRESS_MS          = 800;
constexpr uint32_t UI_AUTORETURN_MS       = 2500;
constexpr uint32_t TEMPO_LED_PULSE_US     = 10000UL;  // 10 ms crisp tick on beats 2, 3, 4
constexpr uint32_t TEMPO_LED_BEAT1_US     = 85000UL;  // 85 ms strong accent pulse on Beat 1

constexpr uint8_t  GATE_MIN           = 10;
constexpr uint8_t  GATE_MAX           = 100;
constexpr uint8_t  GATE_STEP          = 5;

constexpr uint16_t BPM_MIN            = 40;
constexpr uint16_t BPM_MAX            = 240;

constexpr uint8_t  SWING_MIN          = 50;  // 50% = straight
constexpr uint8_t  SWING_MAX          = 75;  // 75% = hard dotted-16th swing

// Built-in TEST -> MIDI OUT arpeggio: C4, E4, G4, C5, D5 (do, mi, sol, do, ré)
constexpr uint8_t TEST_ARP_NOTES[] = { 60, 64, 67, 72, 74 };
constexpr uint8_t TEST_ARP_COUNT   = sizeof(TEST_ARP_NOTES) / sizeof(TEST_ARP_NOTES[0]);

Adafruit_SSD1306 display(OLED_WIDTH, OLED_HEIGHT, &Wire, -1);
Preferences prefs;
MidiTransport midi;
Arpeggiator arp;
Arpeggiator testArp;
StepSequencer seq;

// Software-debounced buttons (EC11 A/B rotation uses hardware RC + quadrature ISR)
Button btnEnc(TEST_ENC_SW, DEBOUNCE_MS, LONG_PRESS_MS);
Button btnRec(TEST_REC_SW, DEBOUNCE_MS, 1000);
Button btnPlay(TEST_PLAY_SW, DEBOUNCE_MS, LONG_PRESS_MS);
Button btnRest(TEST_REST_SW, DEBOUNCE_MS, LONG_PRESS_MS);

enum class UiScreen : uint8_t {
    // Normal performance menu (auto-returns to UI_GATE after 2500 ms)
    UI_GATE,
    UI_BPM,
    UI_RATE,
    UI_SWING,
    UI_ARP_DIR,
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

enum class ClockMode : uint8_t {
    INT,
    EXT_MIDI
};

enum class LaunchQuantize : uint8_t {
    INSTANT,
    NEXT_BEAT,
    NEXT_BAR,
    COUNT
};

const char* launchQuantizeToString(LaunchQuantize q) {
    switch (q) {
        case LaunchQuantize::INSTANT:   return "INSTANT";
        case LaunchQuantize::NEXT_BEAT: return "NEXT BEAT";
        case LaunchQuantize::NEXT_BAR:  return "NEXT BAR";
        default:                        return "NEXT BAR";
    }
}

enum class ClockDivision : uint8_t {
    DIV_1_4,
    DIV_1_8,
    DIV_1_8T,
    DIV_1_16,
    DIV_1_16T,
    DIV_1_32,
    COUNT
};

uint8_t divisionToTicks(ClockDivision div) {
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

const char* divisionToString(ClockDivision div) {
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

enum class DeviceMode : uint8_t {
    ARP,
    SEQ
};

// Application state
bool oledReady            = false;
bool uiDirty              = true;
UiScreen currentScreen    = UiScreen::UI_GATE;
DeviceMode currentMode    = DeviceMode::ARP;
ArpDirection arpDirection = ArpDirection::UP;
uint8_t gatePercent       = 75;
uint16_t bpm              = 120;
ClockDivision clockDiv    = ClockDivision::DIV_1_8;  // 1/8 note default
uint8_t swingPercent      = 50;
uint8_t midiInChannel       = 0;  // 0 = ALL (Omni), 1..16 = specific channel
uint8_t midiOutChannel      = 1;  // 1..16
ClockMode clockMode         = ClockMode::INT;
LaunchQuantize launchQuant  = LaunchQuantize::NEXT_BAR;
uint32_t lastUiActivityMs   = 0;
int32_t menuDetentAccum     = 0;

// External MIDI Clock (24 PPQN) & 4-beat bar tracking state
uint32_t lastExtTickUs    = 0;
uint32_t lastExtQuarterUs = 0;
uint32_t smoothQuarterUs  = 500000UL;  // 120 BPM default (60M / 120)
uint16_t extMeasuredBpm   = 0;
uint8_t  extTickCount     = 0;         // 0..23 within quarter note
uint8_t  extBarBeat       = 0;         // 0..3 within 4-beat bar (0 = Beat 1)
uint8_t  intBarBeat       = 0;         // 0..3 for internal clock Beat-1 LED accent
bool     extClockActive   = false;
bool     extQuarterValid  = false;
bool     extSwingPending  = false;
uint32_t extSwingFireUs   = 0;
uint32_t extSwingStepUs   = 125000UL;
bool     launchArmed      = false;     // Waiting for Beat 1 / next beat to launch PLAY

// System menu selector (false = SETTINGS, true = TEST)
bool sysSelectIsTest      = false;

// TEST -> BUTTONS & ENCODER state
char testHwMain[16]       = "READY";
char testHwSub[22]        = "HOLD ENC TO EXIT";
int32_t testEncCounter    = 0;

// TEST -> MIDI IN monitor state
char testMidiInMain[16]   = "WAIT...";
char testMidiInSub[22]    = "SEND MIDI NOTES";

// TEST -> MIDI OUT last displayed note
int16_t testOutLastNote   = -1;

// Active pass-through note tracker (prevents stuck notes when PLAY/mode changes)
constexpr uint8_t MAX_PASSTHRU_NOTES = 16;
uint8_t passThruNotes[MAX_PASSTHRU_NOTES] = {};
uint8_t passThruCount = 0;

void passThruNoteOn(uint8_t note, uint8_t vel) {
    midi.sendNoteOn(note, vel, midiOutChannel);
    for (uint8_t i = 0; i < passThruCount; ++i) {
        if (passThruNotes[i] == note) {
            return;
        }
    }
    if (passThruCount < MAX_PASSTHRU_NOTES) {
        passThruNotes[passThruCount++] = note;
    }
}

void passThruNoteOff(uint8_t note, uint8_t vel = 0) {
    midi.sendNoteOff(note, vel, midiOutChannel);
    for (uint8_t i = 0; i < passThruCount; ++i) {
        if (passThruNotes[i] == note) {
            for (uint8_t j = i; j + 1 < passThruCount; ++j) {
                passThruNotes[j] = passThruNotes[j + 1];
            }
            --passThruCount;
            return;
        }
    }
}

void allPassThruNotesOff() {
    for (uint8_t i = 0; i < passThruCount; ++i) {
        midi.sendNoteOff(passThruNotes[i], 0, midiOutChannel);
    }
    passThruCount = 0;
}

// Tempo LED non-blocking pulse state
uint32_t ledTurnOnUs   = 0;
uint32_t ledPulseDurUs = TEMPO_LED_PULSE_US;
bool ledTempoIsOn      = false;

// EC11 quadrature Gray-code state table (4 transitions per mechanical detent)
portMUX_TYPE encMux = portMUX_INITIALIZER_UNLOCKED;
volatile int32_t encQuarterSteps = 0;
volatile uint8_t encPrevState = 0;

constexpr int8_t ENC_QUAD_TABLE[16] = {
     0, -1,  1,  0,
     1,  0,  0, -1,
    -1,  0,  0,  1,
     0,  1, -1,  0
};

void IRAM_ATTR onEncoderEdge() {
    const uint8_t curState = (static_cast<uint8_t>(digitalRead(TEST_ENC_A)) << 1) |
                              static_cast<uint8_t>(digitalRead(TEST_ENC_B));
    const uint8_t idx = (encPrevState << 2) | curState;
    encPrevState = curState;

    portENTER_CRITICAL_ISR(&encMux);
    encQuarterSteps += ENC_QUAD_TABLE[idx];
    portEXIT_CRITICAL_ISR(&encMux);
}

int32_t consumeEncoderDetents() {
    int32_t detents = 0;
    portENTER_CRITICAL(&encMux);
    detents = encQuarterSteps / 4;
    encQuarterSteps %= 4;
    portEXIT_CRITICAL(&encMux);
    return detents;
}

bool isSystemScreen(UiScreen s) {
    return s >= UiScreen::UI_SYS_SELECT;
}

void saveSettings() {
    prefs.begin("arpg", false);
    prefs.putUChar("inCh", midiInChannel);
    prefs.putUChar("outCh", midiOutChannel);
    prefs.putUChar("clk", static_cast<uint8_t>(clockMode));
    prefs.putUChar("lnch", static_cast<uint8_t>(launchQuant));
    prefs.end();
}

void loadSettings() {
    prefs.begin("arpg", true);
    const uint8_t savedIn   = prefs.getUChar("inCh", 0);
    const uint8_t savedOut  = prefs.getUChar("outCh", 1);
    const uint8_t savedClk  = prefs.getUChar("clk", 0);
    const uint8_t savedLnch = prefs.getUChar("lnch", static_cast<uint8_t>(LaunchQuantize::NEXT_BAR));
    prefs.end();

    midiInChannel  = (savedIn <= 16) ? savedIn : 0;
    midiOutChannel = (savedOut >= 1 && savedOut <= 16) ? savedOut : 1;
    clockMode      = (savedClk == 1) ? ClockMode::EXT_MIDI : ClockMode::INT;
    launchQuant    = (savedLnch < static_cast<uint8_t>(LaunchQuantize::COUNT))
                         ? static_cast<LaunchQuantize>(savedLnch)
                         : LaunchQuantize::NEXT_BAR;
}

void triggerTempoLedPulse(uint32_t nowUs, bool isBeatOne = false) {
    digitalWrite(TEST_LED_TEMPO, HIGH);
    ledTurnOnUs = nowUs;
    ledPulseDurUs = isBeatOne ? TEMPO_LED_BEAT1_US : TEMPO_LED_PULSE_US;
    ledTempoIsOn = true;
}

void updateTempoLedOff(uint32_t nowUs) {
    if (ledTempoIsOn && (nowUs - ledTurnOnUs) >= ledPulseDurUs) {
        digitalWrite(TEST_LED_TEMPO, LOW);
        ledTempoIsOn = false;
    }
}

void updateStatusLeds() {
    if (currentScreen == UiScreen::UI_TEST_HW) {
        return;  // Handled directly by handleHwTestMode()
    }
    if (currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        digitalWrite(TEST_LED_REC, LOW);
        digitalWrite(TEST_LED_PLAY, testArp.isPlaying() ? HIGH : LOW);
        return;
    }
    if (isSystemScreen(currentScreen)) {
        digitalWrite(TEST_LED_REC, LOW);
        digitalWrite(TEST_LED_PLAY, LOW);
        return;
    }

    if (currentMode == DeviceMode::ARP) {
        digitalWrite(TEST_LED_REC, arp.isHoldEnabled() ? HIGH : LOW);
        digitalWrite(TEST_LED_PLAY, arp.isPlaying() ? HIGH : LOW);
    } else {
        digitalWrite(TEST_LED_REC, seq.isRecording() ? HIGH : LOW);
        digitalWrite(TEST_LED_PLAY, seq.isPlaying() ? HIGH : LOW);
    }
}

const char* arpDirMainLabel(ArpDirection dir) {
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

const char* arpDirSubLabel(ArpDirection dir) {
    switch (dir) {
        case ArpDirection::UP_DOWN_EXCL:
        case ArpDirection::DOWN_UP_EXCL: return "EXCLUSIVE";
        case ArpDirection::UP_DOWN_INCL:
        case ArpDirection::DOWN_UP_INCL: return "INCLUSIVE";
        default:                         return nullptr;
    }
}

const char* arpDirToLogString(ArpDirection dir) {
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

void drawCenteredText(const char* text, int16_t y, uint8_t textSize) {
    display.setTextSize(textSize);
    int16_t x1 = 0, y1 = 0;
    uint16_t w = 0, h = 0;
    display.getTextBounds(text, 0, y, &x1, &y1, &w, &h);
    const int16_t x = (OLED_WIDTH - static_cast<int16_t>(w)) / 2;
    display.setCursor(x, y);
    display.print(text);
}

void drawStatusBar() {
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);

    char leftBuf[18];
    switch (currentScreen) {
        case UiScreen::UI_SYS_SELECT:
            snprintf(leftBuf, sizeof(leftBuf), "SYSTEM");
            break;
        case UiScreen::UI_SET_MIDI_IN:
        case UiScreen::UI_SET_MIDI_OUT:
        case UiScreen::UI_SET_CLOCK:
        case UiScreen::UI_SET_LAUNCH:
            snprintf(leftBuf, sizeof(leftBuf), "SETTINGS");
            break;
        case UiScreen::UI_TEST_HW:
            snprintf(leftBuf, sizeof(leftBuf), "TEST HW");
            break;
        case UiScreen::UI_TEST_MIDI_IN:
            snprintf(leftBuf, sizeof(leftBuf), "TEST IN");
            break;
        case UiScreen::UI_TEST_MIDI_OUT:
            snprintf(leftBuf, sizeof(leftBuf), "TEST OUT");
            break;
        default:
            if (currentMode == DeviceMode::ARP) {
                const uint8_t n = arp.noteCount();
                if (arp.hasQueuedChord()) {
                    snprintf(leftBuf, sizeof(leftBuf), "ARP HLD>%u", arp.queuedNoteCount());
                } else {
                    const char* state = launchArmed
                                            ? "ARM"
                                            : (arp.isHoldEnabled()
                                                   ? (arp.isPlaying() ? "HOLD" : "H-SP")
                                                   : (arp.isPlaying() ? "PLAY" : "STOP"));
                    if (n > 0) {
                        snprintf(leftBuf, sizeof(leftBuf), "ARP %s %u", state, n);
                    } else {
                        snprintf(leftBuf, sizeof(leftBuf), "ARP %s", state);
                    }
                }
            } else {
                if (launchArmed) {
                    snprintf(leftBuf, sizeof(leftBuf), "SEQ ARM %02u", seq.length());
                } else if (seq.isRecording()) {
                    snprintf(leftBuf, sizeof(leftBuf), "SEQ REC %02u%s",
                             seq.length(),
                             seq.lastRecordedStepIsTied() ? "T" : "");
                } else if (seq.isPlaying()) {
                    const int8_t tr = seq.transposeSemitones();
                    if (tr != 0) {
                        snprintf(leftBuf, sizeof(leftBuf), "SEQ %02u/%02u %+d",
                                 seq.displayedStep() + 1, seq.length(), tr);
                    } else {
                        snprintf(leftBuf, sizeof(leftBuf), "SEQ %02u/%02u",
                                 seq.displayedStep() + 1, seq.length());
                    }
                } else if (seq.length() == 0) {
                    snprintf(leftBuf, sizeof(leftBuf), "SEQ EMPTY");
                } else {
                    snprintf(leftBuf, sizeof(leftBuf), "SEQ 00/%02u", seq.length());
                }
            }
            break;
    }

    display.setCursor(2, 4);
    display.print(leftBuf);

    char bpmBuf[12];
    if (clockMode == ClockMode::EXT_MIDI) {
        if (extClockActive && extMeasuredBpm > 0) {
            snprintf(bpmBuf, sizeof(bpmBuf), "EXT %u", extMeasuredBpm);
        } else {
            snprintf(bpmBuf, sizeof(bpmBuf), "EXT ---");
        }
    } else {
        snprintf(bpmBuf, sizeof(bpmBuf), "%u BPM", bpm);
    }
    int16_t x1 = 0, y1 = 0;
    uint16_t w = 0, h = 0;
    display.getTextBounds(bpmBuf, 0, 4, &x1, &y1, &w, &h);
    display.setCursor(OLED_WIDTH - static_cast<int16_t>(w) - 2, 4);
    display.print(bpmBuf);
}

void drawGateBar(uint8_t percent) {
    constexpr int16_t barX = 10;
    constexpr int16_t barY = 53;
    constexpr int16_t barW = 108;
    constexpr int16_t barH = 7;

    display.drawRect(barX, barY, barW, barH, SSD1306_WHITE);
    const int16_t fillW = ((barW - 4) * percent) / 100;
    if (fillW > 0) {
        display.fillRect(barX + 2, barY + 2, fillW, barH - 4, SSD1306_WHITE);
    }
}

void renderUi() {
    display.clearDisplay();
    drawStatusBar();

    switch (currentScreen) {
        case UiScreen::UI_GATE:
            if (gatePercent >= 100) {
                drawCenteredText("LEGATO", 22, 3);
            } else {
                char buf[8];
                snprintf(buf, sizeof(buf), "%u%%", gatePercent);
                drawCenteredText(buf, 22, 3);
            }
            drawGateBar(gatePercent);
            break;

        case UiScreen::UI_BPM: {
            if (clockMode == ClockMode::EXT_MIDI) {
                drawCenteredText("EXT MIDI CLOCK", 18, 1);
                if (extClockActive && extMeasuredBpm > 0) {
                    char buf[10];
                    snprintf(buf, sizeof(buf), "%u", extMeasuredBpm);
                    drawCenteredText(buf, 30, 2);
                    drawCenteredText("LOCKED TO MASTER", 52, 1);
                } else {
                    drawCenteredText("WAIT...", 30, 2);
                    drawCenteredText("NO CLOCK SIGNAL", 52, 1);
                }
            } else {
                drawCenteredText("TEMPO (BPM)", 19, 1);
                char buf[8];
                snprintf(buf, sizeof(buf), "%u", bpm);
                drawCenteredText(buf, 34, 3);
            }
            break;
        }

        case UiScreen::UI_RATE:
            drawCenteredText("RATE / DIV", 19, 1);
            drawCenteredText(divisionToString(clockDiv), 34, 3);
            break;

        case UiScreen::UI_SWING: {
            drawCenteredText("SWING", 18, 1);
            char buf[8];
            snprintf(buf, sizeof(buf), "%u%%", swingPercent);
            drawCenteredText(buf, 30, 2);
            const char* feel = (swingPercent == 50)
                                   ? "STRAIGHT"
                                   : ((swingPercent == 66 || swingPercent == 67)
                                          ? "TRIPLET"
                                          : "GROOVE");
            drawCenteredText(feel, 52, 1);
            break;
        }

        case UiScreen::UI_ARP_DIR: {
            drawCenteredText("ARP DIRECTION", 18, 1);
            const char* sub = arpDirSubLabel(arpDirection);
            if (sub != nullptr) {
                drawCenteredText(arpDirMainLabel(arpDirection), 30, 2);
                drawCenteredText(sub, 52, 1);
            } else {
                drawCenteredText(arpDirMainLabel(arpDirection), 34, 3);
            }
            break;
        }

        case UiScreen::UI_MODE_SELECT:
            drawCenteredText("MODE", 19, 1);
            drawCenteredText((currentMode == DeviceMode::ARP) ? "ARP" : "SEQ", 34, 3);
            break;

        case UiScreen::UI_SYS_SELECT:
            drawCenteredText("SELECT MENU", 18, 1);
            drawCenteredText(sysSelectIsTest ? "TEST" : "SETTINGS", 30, 2);
            drawCenteredText("CLICK:OK  HOLD:EXIT", 52, 1);
            break;

        case UiScreen::UI_SET_MIDI_IN: {
            drawCenteredText("MIDI IN CHANNEL", 18, 1);
            if (midiInChannel == 0) {
                drawCenteredText("ALL", 30, 2);
            } else {
                char buf[8];
                snprintf(buf, sizeof(buf), "CH %u", midiInChannel);
                drawCenteredText(buf, 30, 2);
            }
            drawCenteredText("CLICK:NEXT HOLD:EXIT", 52, 1);
            break;
        }

        case UiScreen::UI_SET_MIDI_OUT: {
            drawCenteredText("MIDI OUT CHANNEL", 18, 1);
            char buf[8];
            snprintf(buf, sizeof(buf), "CH %u", midiOutChannel);
            drawCenteredText(buf, 30, 2);
            drawCenteredText("CLICK:NEXT HOLD:EXIT", 52, 1);
            break;
        }

        case UiScreen::UI_SET_CLOCK: {
            drawCenteredText("CLOCK SOURCE", 18, 1);
            drawCenteredText((clockMode == ClockMode::EXT_MIDI) ? "EXT MIDI" : "INTERNAL", 30, 2);
            drawCenteredText("CLICK:NEXT HOLD:EXIT", 52, 1);
            break;
        }

        case UiScreen::UI_SET_LAUNCH: {
            drawCenteredText("SYNC LAUNCH", 18, 1);
            drawCenteredText(launchQuantizeToString(launchQuant), 30, 2);
            drawCenteredText("CLICK:NEXT HOLD:EXIT", 52, 1);
            break;
        }

        case UiScreen::UI_TEST_HW:
            drawCenteredText("BUTTONS & ENC", 18, 1);
            drawCenteredText(testHwMain, 30, 2);
            drawCenteredText(testHwSub, 52, 1);
            break;

        case UiScreen::UI_TEST_MIDI_IN:
            drawCenteredText("MIDI IN MONITOR", 18, 1);
            drawCenteredText(testMidiInMain, 30, 2);
            drawCenteredText(testMidiInSub, 52, 1);
            break;

        case UiScreen::UI_TEST_MIDI_OUT: {
            drawCenteredText("ARP OUT (PLAY BTN)", 18, 1);
            if (testArp.isPlaying()) {
                if (testOutLastNote >= 0) {
                    char noteBuf[8];
                    MidiTransport::noteToName(static_cast<uint8_t>(testOutLastNote),
                                              noteBuf, sizeof(noteBuf));
                    drawCenteredText(noteBuf, 30, 2);
                } else {
                    drawCenteredText("PLAY", 30, 2);
                }
                char subBuf[22];
                snprintf(subBuf, sizeof(subBuf), "PLAYING ON CH %u", midiOutChannel);
                drawCenteredText(subBuf, 52, 1);
            } else {
                drawCenteredText("STOPPED", 30, 2);
                char subBuf[22];
                snprintf(subBuf, sizeof(subBuf), "CH %u  PRESS PLAY", midiOutChannel);
                drawCenteredText(subBuf, 52, 1);
            }
            break;
        }
    }

    display.display();
    uiDirty = false;
}

void enterSystemMenu() {
    launchArmed = false;
    allPassThruNotesOff();
    arp.allNotesOff(midi);
    seq.allNotesOff(midi);
    testArp.setPlaying(false, midi, micros());
    sysSelectIsTest = false;
    currentScreen = UiScreen::UI_SYS_SELECT;
    menuDetentAccum = 0;
    updateStatusLeds();
    uiDirty = true;
    Serial.println(F("[SYS] Entered System menu (SETTINGS / TEST)"));
}

void exitSystemMenu() {
    testArp.setPlaying(false, midi, micros());
    testOutLastNote = -1;
    currentScreen = UiScreen::UI_GATE;
    menuDetentAccum = 0;
    updateStatusLeds();
    uiDirty = true;
    Serial.println(F("[SYS] Exited System menu -> UI_GATE"));
}

void enterTestHwScreen() {
    testArp.setPlaying(false, midi, micros());
    currentScreen = UiScreen::UI_TEST_HW;
    snprintf(testHwMain, sizeof(testHwMain), "READY");
    snprintf(testHwSub, sizeof(testHwSub), "HOLD ENC TO EXIT");
    testEncCounter = 0;
    menuDetentAccum = 0;
    uiDirty = true;
}

void enterTestMidiInScreen() {
    testArp.setPlaying(false, midi, micros());
    currentScreen = UiScreen::UI_TEST_MIDI_IN;
    snprintf(testMidiInMain, sizeof(testMidiInMain), "WAIT...");
    snprintf(testMidiInSub, sizeof(testMidiInSub), "SEND MIDI NOTES");
    menuDetentAccum = 0;
    updateStatusLeds();
    uiDirty = true;
}

void enterTestMidiOutScreen() {
    currentScreen = UiScreen::UI_TEST_MIDI_OUT;
    testArp.setBpm(bpm);
    testArp.setGatePercent(gatePercent);
    testArp.setSwingPercent(swingPercent);
    testArp.setTicksPerStep(divisionToTicks(clockDiv));
    testArp.setOutputChannel(midiOutChannel, midi);
    testArp.setDirection(ArpDirection::UP_DOWN_INCL);
    testArp.loadFixedNotes(TEST_ARP_NOTES, TEST_ARP_COUNT, 100);
    testArp.setPlaying(false, midi, micros());
    testOutLastNote = -1;
    menuDetentAccum = 0;
    updateStatusLeds();
    uiDirty = true;
}

void handleEncShortClick() {
    switch (currentScreen) {
        // Normal performance menu cycle
        case UiScreen::UI_GATE:
            currentScreen = UiScreen::UI_BPM;
            break;
        case UiScreen::UI_BPM:
            currentScreen = UiScreen::UI_RATE;
            break;
        case UiScreen::UI_RATE:
            currentScreen = UiScreen::UI_SWING;
            break;
        case UiScreen::UI_SWING:
            currentScreen = (currentMode == DeviceMode::ARP)
                                ? UiScreen::UI_ARP_DIR
                                : UiScreen::UI_MODE_SELECT;
            break;
        case UiScreen::UI_ARP_DIR:
            currentScreen = UiScreen::UI_MODE_SELECT;
            break;
        case UiScreen::UI_MODE_SELECT:
            currentScreen = UiScreen::UI_GATE;
            break;

        // System top-level selector
        case UiScreen::UI_SYS_SELECT:
            if (sysSelectIsTest) {
                enterTestHwScreen();
            } else {
                currentScreen = UiScreen::UI_SET_MIDI_IN;
                updateStatusLeds();
            }
            break;

        // Settings cycle: MIDI IN -> MIDI OUT -> CLOCK -> LAUNCH -> MIDI IN
        case UiScreen::UI_SET_MIDI_IN:
            currentScreen = UiScreen::UI_SET_MIDI_OUT;
            break;
        case UiScreen::UI_SET_MIDI_OUT:
            currentScreen = UiScreen::UI_SET_CLOCK;
            break;
        case UiScreen::UI_SET_CLOCK:
            currentScreen = UiScreen::UI_SET_LAUNCH;
            break;
        case UiScreen::UI_SET_LAUNCH:
            currentScreen = UiScreen::UI_SET_MIDI_IN;
            break;

        // Test cycle: BUTTONS -> MIDI IN -> MIDI OUT -> BUTTONS
        case UiScreen::UI_TEST_HW:
            enterTestMidiInScreen();
            break;
        case UiScreen::UI_TEST_MIDI_IN:
            enterTestMidiOutScreen();
            break;
        case UiScreen::UI_TEST_MIDI_OUT:
            enterTestHwScreen();
            break;
    }

    menuDetentAccum = 0;
    uiDirty = true;
}

void handleHwTestMode(int32_t detents) {
    digitalWrite(TEST_LED_REC, btnRec.isPressed() ? HIGH : LOW);
    digitalWrite(TEST_LED_PLAY, btnPlay.isPressed() ? HIGH : LOW);

    if (detents != 0) {
        testEncCounter += detents;
        snprintf(testHwMain, sizeof(testHwMain), "ENC %+ld",
                 static_cast<long>(testEncCounter));
        snprintf(testHwSub, sizeof(testHwSub), "%s",
                 (detents > 0) ? "CLOCKWISE" : "COUNTER-CW");
        uiDirty = true;
    }

    if (btnRec.wasPressed()) {
        snprintf(testHwMain, sizeof(testHwMain), "REC");
        snprintf(testHwSub, sizeof(testHwSub), "LED_REC ON");
        uiDirty = true;
    } else if (btnRec.wasLongPressed()) {
        snprintf(testHwMain, sizeof(testHwMain), "REC");
        snprintf(testHwSub, sizeof(testHwSub), "LONG PRESS");
        uiDirty = true;
    } else if (btnRec.wasReleased()) {
        snprintf(testHwSub, sizeof(testHwSub), "CLICK:NEXT HOLD:EXIT");
        uiDirty = true;
    }

    if (btnPlay.wasPressed()) {
        snprintf(testHwMain, sizeof(testHwMain), "PLAY");
        snprintf(testHwSub, sizeof(testHwSub), "LED_PLAY ON");
        uiDirty = true;
    } else if (btnPlay.wasReleased()) {
        snprintf(testHwSub, sizeof(testHwSub), "CLICK:NEXT HOLD:EXIT");
        uiDirty = true;
    }

    if (btnRest.wasPressed()) {
        snprintf(testHwMain, sizeof(testHwMain), "REST/TIE");
        snprintf(testHwSub, sizeof(testHwSub), "PRESSED");
        uiDirty = true;
    } else if (btnRest.wasLongPressed()) {
        snprintf(testHwMain, sizeof(testHwMain), "REST/TIE");
        snprintf(testHwSub, sizeof(testHwSub), "TIE (LONG)");
        uiDirty = true;
    } else if (btnRest.wasReleased()) {
        snprintf(testHwSub, sizeof(testHwSub), "CLICK:NEXT HOLD:EXIT");
        uiDirty = true;
    }
}

void applyEncoderDelta(int32_t delta) {
    if (delta == 0) {
        return;
    }

    switch (currentScreen) {
        case UiScreen::UI_GATE: {
            int32_t next = static_cast<int32_t>(gatePercent) + delta * GATE_STEP;
            if (next < GATE_MIN) next = GATE_MIN;
            if (next > GATE_MAX) next = GATE_MAX;
            if (next != gatePercent) {
                gatePercent = static_cast<uint8_t>(next);
                arp.setGatePercent(gatePercent);
                seq.setGatePercent(gatePercent);
                uiDirty = true;
                Serial.printf("Gate: %u%%\n", gatePercent);
            }
            break;
        }

        case UiScreen::UI_BPM: {
            if (clockMode == ClockMode::EXT_MIDI) {
                break;  // Master clock controls BPM in EXT mode
            }
            int32_t next = static_cast<int32_t>(bpm) + delta;
            if (next < BPM_MIN) next = BPM_MIN;
            if (next > BPM_MAX) next = BPM_MAX;
            if (next != bpm) {
                bpm = static_cast<uint16_t>(next);
                arp.setBpm(bpm);
                seq.setBpm(bpm);
                uiDirty = true;
                Serial.printf("BPM: %u\n", bpm);
            }
            break;
        }

        case UiScreen::UI_RATE: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(ClockDivision::COUNT);
                int32_t next = (static_cast<int32_t>(clockDiv) + steps) % count;
                if (next < 0) next += count;
                clockDiv = static_cast<ClockDivision>(next);
                const uint8_t tps = divisionToTicks(clockDiv);
                arp.setTicksPerStep(tps);
                seq.setTicksPerStep(tps);
                testArp.setTicksPerStep(tps);
                extSwingPending = false;
                uiDirty = true;
                Serial.printf("Rate: %s (%u ticks)\n", divisionToString(clockDiv), tps);
            }
            break;
        }

        case UiScreen::UI_SWING: {
            int32_t next = static_cast<int32_t>(swingPercent) + delta;
            if (next < SWING_MIN) next = SWING_MIN;
            if (next > SWING_MAX) next = SWING_MAX;
            if (next != swingPercent) {
                swingPercent = static_cast<uint8_t>(next);
                arp.setSwingPercent(swingPercent);
                seq.setSwingPercent(swingPercent);
                testArp.setSwingPercent(swingPercent);
                uiDirty = true;
                Serial.printf("Swing: %u%%\n", swingPercent);
            }
            break;
        }

        case UiScreen::UI_ARP_DIR: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(ArpDirection::COUNT);
                int32_t next = (static_cast<int32_t>(arpDirection) + steps) % count;
                if (next < 0) next += count;
                arpDirection = static_cast<ArpDirection>(next);
                arp.setDirection(arpDirection);
                uiDirty = true;
                Serial.printf("Arp Dir: %s\n", arpDirToLogString(arpDirection));
            }
            break;
        }

        case UiScreen::UI_MODE_SELECT: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if ((steps & 1) != 0) {
                launchArmed = false;
                allPassThruNotesOff();
                arp.allNotesOff(midi);
                seq.setRecording(false, midi);
                seq.setPlaying(false, midi, micros());
                currentMode = (currentMode == DeviceMode::ARP)
                                  ? DeviceMode::SEQ
                                  : DeviceMode::ARP;
                updateStatusLeds();
                uiDirty = true;
                Serial.printf("Mode: %s\n",
                              (currentMode == DeviceMode::ARP) ? "ARP" : "SEQ");
            }
            break;
        }

        case UiScreen::UI_SYS_SELECT: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if ((steps & 1) != 0) {
                sysSelectIsTest = !sysSelectIsTest;
                uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SET_MIDI_IN: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if (steps != 0) {
                // 0 = ALL, 1..16 = channels 1..16 (17 values total)
                int32_t next = (static_cast<int32_t>(midiInChannel) + steps) % 17;
                if (next < 0) next += 17;
                midiInChannel = static_cast<uint8_t>(next);
                saveSettings();
                uiDirty = true;
                if (midiInChannel == 0) {
                    Serial.println(F("[SET] MIDI IN Channel: ALL"));
                } else {
                    Serial.printf("[SET] MIDI IN Channel: %u\n", midiInChannel);
                }
            }
            break;
        }

        case UiScreen::UI_SET_MIDI_OUT: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if (steps != 0) {
                // 1..16 (16 values total)
                int32_t zeroBased = (static_cast<int32_t>(midiOutChannel - 1) + steps) % 16;
                if (zeroBased < 0) zeroBased += 16;
                allPassThruNotesOff();
                midiOutChannel = static_cast<uint8_t>(zeroBased + 1);
                arp.setOutputChannel(midiOutChannel, midi);
                seq.setOutputChannel(midiOutChannel, midi);
                testArp.setOutputChannel(midiOutChannel, midi);
                saveSettings();
                uiDirty = true;
                Serial.printf("[SET] MIDI OUT Channel: %u\n", midiOutChannel);
            }
            break;
        }

        case UiScreen::UI_SET_CLOCK: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if ((steps & 1) != 0) {
                clockMode = (clockMode == ClockMode::INT)
                                ? ClockMode::EXT_MIDI
                                : ClockMode::INT;
                extTickCount = 0;
                extBarBeat = 0;
                extSwingPending = false;
                extClockActive = false;
                extQuarterValid = false;
                lastExtQuarterUs = 0;
                extMeasuredBpm = 0;
                launchArmed = false;
                saveSettings();
                uiDirty = true;
                Serial.printf("[SET] Clock Source: %s\n",
                              (clockMode == ClockMode::EXT_MIDI) ? "EXT MIDI" : "INTERNAL");
            }
            break;
        }

        case UiScreen::UI_SET_LAUNCH: {
            menuDetentAccum += delta;
            const int32_t steps = menuDetentAccum / 2;
            menuDetentAccum %= 2;
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(LaunchQuantize::COUNT);
                int32_t next = (static_cast<int32_t>(launchQuant) + steps) % count;
                if (next < 0) next += count;
                launchQuant = static_cast<LaunchQuantize>(next);
                arp.setChordQuantizeMode(static_cast<uint8_t>(launchQuant));
                saveSettings();
                uiDirty = true;
                Serial.printf("[SET] Sync Launch: %s\n", launchQuantizeToString(launchQuant));
            }
            break;
        }

        case UiScreen::UI_TEST_HW:
        case UiScreen::UI_TEST_MIDI_IN:
        case UiScreen::UI_TEST_MIDI_OUT:
            break;
    }
}
void dispatchExternalStep(uint32_t nowUs, uint32_t stepUs) {
    if (currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        testArp.triggerStep(nowUs, stepUs, midi, true);
        if (testArp.isPlaying() && testArp.lastPlayedNote() != testOutLastNote) {
            testOutLastNote = testArp.lastPlayedNote();
            uiDirty = true;
        }
    } else if (!isSystemScreen(currentScreen)) {
        if (currentMode == DeviceMode::ARP) {
            arp.triggerStep(nowUs, stepUs, midi, true);
        } else {
            if (seq.triggerStep(nowUs, stepUs, midi, true)) {
                uiDirty = true;
            }
        }
    }
}

void handleExternalClockTick(uint32_t nowUs) {
    midi.sendRealTime(0xF8);

    if (clockMode != ClockMode::EXT_MIDI) {
        return;
    }

    lastExtTickUs = nowUs;
    if (!extClockActive) {
        extClockActive = true;
        uiDirty = true;
    }

    // Measure BPM every full quarter note (24 ticks) to completely reject USB-MIDI jitter
    if (extTickCount == 0) {
        const bool isBeatOne = (extBarBeat == 0);
        triggerTempoLedPulse(nowUs, isBeatOne);

        // Commit queued ARP HOLD chord change dead-on the beat or Beat 1
        if (currentMode == DeviceMode::ARP && arp.hasQueuedChord() &&
            (launchQuant == LaunchQuantize::NEXT_BEAT || isBeatOne)) {
            if (arp.applyQueuedChord()) {
                uiDirty = true;
            }
        }

        // Fire armed quantized launch dead-on the beat or Beat 1 of the bar
        if (launchArmed && !isSystemScreen(currentScreen) &&
            (launchQuant == LaunchQuantize::NEXT_BEAT || isBeatOne)) {
            launchArmed = false;
            allPassThruNotesOff();
            if (currentMode == DeviceMode::ARP) {
                arp.resetPattern();
                arp.setPlaying(true, midi, nowUs);
            } else {
                seq.setPlaying(true, midi, nowUs, true);
            }
            updateStatusLeds();
            uiDirty = true;
        }

        extBarBeat = (extBarBeat + 1U) % 4U;

        if (lastExtQuarterUs != 0) {
            const uint32_t qDt = nowUs - lastExtQuarterUs;
            // Valid range: 30 BPM (2,000,000 us) to 300 BPM (200,000 us)
            if (qDt >= 200000UL && qDt <= 2000000UL) {
                if (!extQuarterValid) {
                    smoothQuarterUs = qDt;
                    extQuarterValid = true;
                } else {
                    smoothQuarterUs = (smoothQuarterUs * 3UL + qDt) / 4UL;
                }
                const uint16_t measured = static_cast<uint16_t>(
                    constrain((60000000UL + (smoothQuarterUs / 2UL)) / smoothQuarterUs,
                              30UL, 300UL));
                if (measured != extMeasuredBpm) {
                    extMeasuredBpm = measured;
                    uiDirty = true;
                }
            }
        }
        lastExtQuarterUs = nowUs;
    }

    const uint8_t ticksPerStep = divisionToTicks(clockDiv);
    const bool isTriplet       = (ticksPerStep == 8 || ticksPerStep == 4);
    const uint32_t baseStepUs  = (smoothQuarterUs * static_cast<uint32_t>(ticksPerStep)) / 24UL;
    const uint32_t pairUs      = baseStepUs * 2UL;

    if ((extTickCount % ticksPerStep) == 0U) {
        const uint8_t stepInBeat = extTickCount / ticksPerStep;
        const bool isEvenStep = ((stepInBeat & 1U) == 0U);

        if (isTriplet || swingPercent <= 50) {
            extSwingPending = false;
            dispatchExternalStep(nowUs, baseStepUs);
        } else {
            const uint32_t evenUs = (pairUs * static_cast<uint32_t>(swingPercent)) / 100UL;
            const uint32_t oddUs  = pairUs - evenUs;
            if (isEvenStep) {
                extSwingPending = false;
                dispatchExternalStep(nowUs, evenUs);
            } else {
                const uint32_t swingDelayUs =
                    (pairUs * static_cast<uint32_t>(swingPercent - 50)) / 100UL;
                extSwingFireUs  = nowUs + swingDelayUs;
                extSwingStepUs  = oddUs;
                extSwingPending = true;
            }
        }
    }

    extTickCount = (extTickCount + 1U) % 24U;
}

void handleExternalTransport(MidiMessage::Type type, uint32_t nowUs) {
    if (type == MidiMessage::Type::START) {
        midi.sendRealTime(0xFA);
        if (clockMode != ClockMode::EXT_MIDI) return;
        extTickCount = 0;
        extBarBeat = 0;
        extSwingPending = false;
        launchArmed = false;
        lastExtQuarterUs = 0;
        extQuarterValid = false;
        if (!isSystemScreen(currentScreen)) {
            allPassThruNotesOff();
            if (currentMode == DeviceMode::ARP) {
                arp.resetPattern();
                arp.setPlaying(true, midi, nowUs);
            } else if (!seq.isRecording()) {
                seq.setPlaying(true, midi, nowUs, true);
            }
            updateStatusLeds();
            uiDirty = true;
        }
    } else if (type == MidiMessage::Type::CONTINUE) {
        midi.sendRealTime(0xFB);
        if (clockMode != ClockMode::EXT_MIDI) return;
        extSwingPending = false;
        launchArmed = false;
        if (!isSystemScreen(currentScreen)) {
            allPassThruNotesOff();
            if (currentMode == DeviceMode::ARP) {
                arp.setPlaying(true, midi, nowUs);
            } else if (!seq.isRecording()) {
                seq.setPlaying(true, midi, nowUs, false);
            }
            updateStatusLeds();
            uiDirty = true;
        }
    } else if (type == MidiMessage::Type::STOP) {
        midi.sendRealTime(0xFC);
        if (clockMode != ClockMode::EXT_MIDI) return;
        extSwingPending = false;
        launchArmed = false;
        if (!isSystemScreen(currentScreen)) {
            if (currentMode == DeviceMode::ARP) {
                arp.setPlaying(false, midi, nowUs);
            } else {
                seq.setPlaying(false, midi, nowUs);
            }
            updateStatusLeds();
            uiDirty = true;
        }
    }
}
}  // namespace

void setup() {
    midi.begin();
    Serial.begin(115200);

    const uint32_t startMs = millis();
    while (!Serial && (millis() - startMs < 2000)) {
        // wait briefly for USB CDC enumeration
    }

    loadSettings();

    Serial.println();
#if defined(USE_USB_MIDI)
    Serial.println(F("=== Arpeggiator Ready (USB-MIDI) ==="));
#else
    Serial.println(F("=== Arpeggiator Ready (DIN-5 UART1) ==="));
#endif
    Serial.printf("Settings: MIDI IN=%s, MIDI OUT=CH %u\n",
                  (midiInChannel == 0) ? "ALL" : String(midiInChannel).c_str(),
                  midiOutChannel);

    btnEnc.begin();
    btnRec.begin();
    btnPlay.begin();
    btnRest.begin();

    pinMode(TEST_ENC_A, INPUT_PULLUP);
    pinMode(TEST_ENC_B, INPUT_PULLUP);

    pinMode(TEST_LED_REC, OUTPUT);
    pinMode(TEST_LED_PLAY, OUTPUT);
    pinMode(TEST_LED_TEMPO, OUTPUT);
    digitalWrite(TEST_LED_TEMPO, LOW);

    const uint8_t initTps = divisionToTicks(clockDiv);
    arp.setBpm(bpm);
    arp.setGatePercent(gatePercent);
    arp.setSwingPercent(swingPercent);
    arp.setTicksPerStep(initTps);
    arp.setChordQuantizeMode(static_cast<uint8_t>(launchQuant));
    arp.setOutputChannel(midiOutChannel, midi);
    arp.setDirection(arpDirection);

    seq.setBpm(bpm);
    seq.setGatePercent(gatePercent);
    seq.setSwingPercent(swingPercent);
    seq.setTicksPerStep(initTps);
    seq.setOutputChannel(midiOutChannel, midi);

    testArp.setBpm(bpm);
    testArp.setGatePercent(gatePercent);
    testArp.setSwingPercent(swingPercent);
    testArp.setTicksPerStep(divisionToTicks(clockDiv));
    testArp.setOutputChannel(midiOutChannel, midi);
    testArp.setDirection(ArpDirection::UP_DOWN_INCL);
    testArp.loadFixedNotes(TEST_ARP_NOTES, TEST_ARP_COUNT, 100);
    testArp.setPlaying(false, midi, micros());

    updateStatusLeds();

    encPrevState = (static_cast<uint8_t>(digitalRead(TEST_ENC_A)) << 1) |
                    static_cast<uint8_t>(digitalRead(TEST_ENC_B));
    attachInterrupt(digitalPinToInterrupt(TEST_ENC_A), onEncoderEdge, CHANGE);
    attachInterrupt(digitalPinToInterrupt(TEST_ENC_B), onEncoderEdge, CHANGE);

    Wire.begin(TEST_OLED_SDA, TEST_OLED_SCL, OLED_I2C_FREQ);
    if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)) {
        Serial.println(F("ERROR: SSD1306 init failed!"));
        return;
    }

    oledReady = true;
    display.setTextWrap(false);
    lastUiActivityMs = millis();
    renderUi();
}

void loop() {
    const uint32_t nowUs = micros();
    const uint32_t nowMs = millis();

    // 1. Poll MIDI IN continuously
    MidiMessage msg;
    while (midi.poll(msg)) {
        // System Real-Time clock/transport messages (0xF8/0xFA/0xFB/0xFC)
        if (msg.type == MidiMessage::Type::CLOCK) {
            handleExternalClockTick(nowUs);
            continue;
        }
        if (msg.type == MidiMessage::Type::START ||
            msg.type == MidiMessage::Type::CONTINUE ||
            msg.type == MidiMessage::Type::STOP) {
            handleExternalTransport(msg.type, nowUs);
            continue;
        }

        if (currentScreen == UiScreen::UI_TEST_MIDI_IN) {
            // Monitor ALL channels regardless of MIDI IN channel filter
            char noteBuf[8];
            MidiTransport::noteToName(msg.note, noteBuf, sizeof(noteBuf));
            snprintf(testMidiInMain, sizeof(testMidiInMain), "%s (%u)", noteBuf, msg.note);
            snprintf(testMidiInSub, sizeof(testMidiInSub), "%s CH:%u V:%u",
                     (msg.type == MidiMessage::Type::NOTE_ON) ? "ON " : "OFF",
                     msg.channel, msg.vel);
            uiDirty = true;
            Serial.printf("[TEST IN] %s %s (%u) ch=%u vel=%u\n",
                          (msg.type == MidiMessage::Type::NOTE_ON) ? "NoteOn" : "NoteOff",
                          noteBuf, msg.note, msg.channel, msg.vel);
            continue;
        }

        if (isSystemScreen(currentScreen)) {
            continue;
        }

        // Apply configured MIDI IN channel filter (0 = ALL)
        if (midiInChannel != 0 && msg.channel != midiInChannel) {
            continue;
        }

        if (currentMode == DeviceMode::ARP) {
            const uint8_t prevCount = arp.noteCount();
            const uint8_t prevQueued = arp.queuedNoteCount();
            const bool prevHasQueued = arp.hasQueuedChord();
            if (msg.type == MidiMessage::Type::NOTE_ON) {
                arp.handleNoteOn(msg.note, msg.vel, nowUs);
                if (!arp.isPlaying()) {
                    passThruNoteOn(msg.note, msg.vel);
                }
            } else if (msg.type == MidiMessage::Type::NOTE_OFF) {
                arp.handleNoteOff(msg.note, midi);
                if (!arp.isPlaying()) {
                    passThruNoteOff(msg.note, msg.vel);
                }
            }
            if (arp.noteCount() != prevCount ||
                arp.queuedNoteCount() != prevQueued ||
                arp.hasQueuedChord() != prevHasQueued) {
                uiDirty = true;
            }
        } else {
            // SEQ mode: record step notes when armed, pass-through audition whenever not playing
            if (seq.isRecording()) {
                if (msg.type == MidiMessage::Type::NOTE_ON) {
                    passThruNoteOn(msg.note, msg.vel);
                    seq.recordNoteOn(msg.note, msg.vel);
                } else if (msg.type == MidiMessage::Type::NOTE_OFF) {
                    passThruNoteOff(msg.note, msg.vel);
                    if (seq.recordNoteOff(msg.note)) {
                        uiDirty = true;
                        Serial.printf("[SEQ] Recorded step %02u\n", seq.length());
                    }
                }
            } else if (seq.isPlaying()) {
                // Live transpose relative to the sequence's initial note (does not restart)
                if (msg.type == MidiMessage::Type::NOTE_ON) {
                    seq.transposeToNote(msg.note);
                    uiDirty = true;
                    Serial.printf("[SEQ] Transpose: %+d st\n", seq.transposeSemitones());
                }
            } else {
                if (msg.type == MidiMessage::Type::NOTE_ON) {
                    passThruNoteOn(msg.note, msg.vel);
                } else if (msg.type == MidiMessage::Type::NOTE_OFF) {
                    passThruNoteOff(msg.note, msg.vel);
                }
            }
        }
    }

    // 2. Tick active engine (Internal clock OR External 24 PPQN clock + Gate Offs)
    bool beatPulse = false;
    if (clockMode == ClockMode::EXT_MIDI) {
        // Handle pending swung off-beat step
        if (extSwingPending && static_cast<int32_t>(nowUs - extSwingFireUs) >= 0) {
            extSwingPending = false;
            dispatchExternalStep(nowUs, extSwingStepUs);
        }

        // Always service non-blocking Gate Offs
        arp.updateGateOff(nowUs, midi);
        seq.updateGateOff(nowUs, midi);
        testArp.updateGateOff(nowUs, midi);

        // Detect external clock loss (> 500 ms without 0xF8)
        if (extClockActive && (nowUs - lastExtTickUs) > 500000UL) {
            extClockActive = false;
            extQuarterValid = false;
            lastExtQuarterUs = 0;
            extSwingPending = false;
            uiDirty = true;
        }
    } else if (currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        beatPulse = testArp.update(nowUs, midi);
        if (testArp.isPlaying() && testArp.lastPlayedNote() != testOutLastNote) {
            testOutLastNote = testArp.lastPlayedNote();
            uiDirty = true;
        }
    } else if (!isSystemScreen(currentScreen)) {
        if (currentMode == DeviceMode::ARP) {
            const bool hadQueued = arp.hasQueuedChord();
            beatPulse = arp.update(nowUs, midi, true);
            if (hadQueued && !arp.hasQueuedChord()) {
                uiDirty = true;
            }
        } else {
            bool stepAdvanced = false;
            beatPulse = seq.update(nowUs, midi, true, stepAdvanced);
            if (stepAdvanced) {
                uiDirty = true;
            }
        }
    } else {
        // Keep master tempo LED ticking silently in Settings/other Test screens
        beatPulse = arp.update(nowUs, midi, false);
    }

    if (beatPulse) {
        triggerTempoLedPulse(nowUs, intBarBeat == 0);
        intBarBeat = (intBarBeat + 1U) % 4U;
    }
    updateTempoLedOff(nowUs);

    // Blink LED_PLAY rapidly while waiting for quantized Beat-1 / Next-Beat launch
    if (launchArmed && !isSystemScreen(currentScreen)) {
        digitalWrite(TEST_LED_PLAY, ((nowMs / 120U) & 1U) ? HIGH : LOW);
    }

    if (!oledReady) {
        return;
    }

    // 3. Update all 4 software-debounced buttons
    btnEnc.update(nowMs);
    btnRec.update(nowMs);
    btnPlay.update(nowMs);
    btnRest.update(nowMs);

    // 4. Consume encoder rotation
    const int32_t detents = consumeEncoderDetents();

    // 5. Long-press ENC_SW enters or exits the System (Settings/Test) menu
    if (btnEnc.wasLongPressed()) {
        if (isSystemScreen(currentScreen)) {
            exitSystemMenu();
        } else {
            enterSystemMenu();
        }
    } else if (btnEnc.wasShortPressed()) {
        lastUiActivityMs = nowMs;
        handleEncShortClick();
    }

    // 6. Mode-specific button & encoder handling
    if (currentScreen == UiScreen::UI_TEST_HW) {
        handleHwTestMode(detents);
    } else if (currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        if (btnPlay.wasPressed()) {
            testArp.setPlaying(!testArp.isPlaying(), midi, nowUs);
            if (!testArp.isPlaying()) {
                testOutLastNote = -1;
            }
            updateStatusLeds();
            uiDirty = true;
            Serial.printf("[TEST OUT] Demo arp %s (CH %u)\n",
                          testArp.isPlaying() ? "PLAY" : "STOP", midiOutChannel);
        }
    } else if (isSystemScreen(currentScreen)) {
        if (detents != 0) {
            applyEncoderDelta(detents);
        }
    } else {
        // Normal Performance Mode
        if (currentMode == DeviceMode::ARP) {
            if (btnRec.wasPressed()) {
                arp.setHold(!arp.isHoldEnabled(), midi);
                updateStatusLeds();
                uiDirty = true;
                Serial.printf("ARP HOLD: %s\n", arp.isHoldEnabled() ? "ON" : "OFF");
            }
            if (btnPlay.wasPressed()) {
                if (arp.isPlaying()) {
                    launchArmed = false;
                    arp.setPlaying(false, midi, nowUs);
                } else if (launchArmed) {
                    launchArmed = false;
                } else if (clockMode == ClockMode::EXT_MIDI && extClockActive &&
                           launchQuant != LaunchQuantize::INSTANT) {
                    launchArmed = true;
                } else {
                    allPassThruNotesOff();
                    arp.resetPattern();
                    arp.setPlaying(true, midi, nowUs);
                }
                updateStatusLeds();
                uiDirty = true;
                Serial.printf("ARP PLAY: %s\n",
                              launchArmed ? "ARMED" : (arp.isPlaying() ? "ON" : "STOP"));
            }
        } else {
            // SEQ mode transport, REC/CLEAR, and REST/TIE controls
            if (btnRec.wasLongPressed()) {
                launchArmed = false;
                allPassThruNotesOff();
                seq.clear(midi);
                updateStatusLeds();
                uiDirty = true;
                Serial.println(F("[SEQ] Sequence CLEARED"));
            } else if (btnRec.wasShortPressed()) {
                launchArmed = false;
                allPassThruNotesOff();
                seq.setRecording(!seq.isRecording(), midi);
                updateStatusLeds();
                uiDirty = true;
                Serial.printf("[SEQ] REC: %s (steps=%u)\n",
                              seq.isRecording() ? "ARMED" : "OFF", seq.length());
            }

            if (btnPlay.wasPressed()) {
                if (seq.isPlaying()) {
                    launchArmed = false;
                    seq.setPlaying(false, midi, nowUs);
                } else if (launchArmed) {
                    launchArmed = false;
                } else if (seq.length() > 0 && clockMode == ClockMode::EXT_MIDI &&
                           extClockActive && launchQuant != LaunchQuantize::INSTANT) {
                    seq.setRecording(false, midi);
                    launchArmed = true;
                } else {
                    allPassThruNotesOff();
                    seq.setPlaying(true, midi, nowUs, true);
                }
                updateStatusLeds();
                uiDirty = true;
                Serial.printf("[SEQ] PLAY: %s (steps=%u)\n",
                              launchArmed ? "ARMED" : (seq.isPlaying() ? "ON" : "STOP"),
                              seq.length());
            }

            if (seq.isRecording()) {
                if (btnRest.wasLongPressed()) {
                    if (seq.toggleTieOnLastStep()) {
                        uiDirty = true;
                        Serial.printf("[SEQ] TIE %s on step %02u\n",
                                      seq.lastRecordedStepIsTied() ? "ON" : "OFF",
                                      seq.length());
                    }
                } else if (btnRest.wasShortPressed()) {
                    if (seq.recordRest()) {
                        uiDirty = true;
                        Serial.printf("[SEQ] Recorded REST at step %02u\n", seq.length());
                    }
                }
            }
        }

        if (detents != 0) {
            lastUiActivityMs = nowMs;
            applyEncoderDelta(detents);
        }

        // Auto-return to UI_GATE after 2500 ms of inactivity (performance mode only)
        if (currentScreen != UiScreen::UI_GATE &&
            (nowMs - lastUiActivityMs) >= UI_AUTORETURN_MS) {
            currentScreen = UiScreen::UI_GATE;
            menuDetentAccum = 0;
            uiDirty = true;
        }
    }

    // 7. Redraw OLED only when UI state changed
    if (uiDirty) {
        renderUi();
    }
}
