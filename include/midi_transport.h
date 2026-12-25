#pragma once

#include <Arduino.h>
#include "pins.h"

#if defined(USE_USB_MIDI)
#include <FS.h>
#include "USB.h"
#include "USBMIDI.h"
#endif

// ============================================================================
// Dual MIDI Transport (Simultaneous USB-MIDI + DIN-5 UART1 on PCB V1.0)
// Supports Note On/Off, CC, Pitch Bend + System Real-Time (Clock/Start/Cont/Stop)
// ============================================================================

struct MidiMessage {
    enum class Type : uint8_t {
        NONE,
        NOTE_ON,
        NOTE_OFF,
        CONTROL_CHANGE,  // 0xB0 (Mod wheel CC#1, knobs, etc.)
        PITCH_BEND,      // 0xE0 (14-bit pitch wheel: d1=LSB, d2=MSB)
        CLOCK,           // 0xF8 (24 PPQN)
        START,           // 0xFA
        CONTINUE,        // 0xFB
        STOP             // 0xFC
    };

    enum class Source : uint8_t {
        NONE,
        USB,
        DIN
    };

    Type    type    = Type::NONE;
    Source  source  = Source::NONE;
    uint8_t channel = 1;  // 1..16
    uint8_t note    = 0;  // 0..127 (or CC number / Pitch Bend LSB)
    uint8_t vel     = 0;  // 0..127 (or CC value  / Pitch Bend MSB)
};

class MidiTransport {
public:
    void begin();

    void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel = 1);
    void sendNoteOff(uint8_t note, uint8_t velocity = 0, uint8_t channel = 1);
    void sendControlChange(uint8_t controller, uint8_t value, uint8_t channel = 1);
    void sendPitchBend(uint8_t lsb, uint8_t msb, uint8_t channel = 1);
    void sendRealTime(uint8_t rtByte);

    // Soft-Thru for external clock/transport (DIN-5 OUT only, avoids DAW USB loop)
    void forwardExternalRealTime(uint8_t rtByte);

    // Non-blocking poll across all active inputs (USB-MIDI and DIN-5 UART1)
    bool poll(MidiMessage& out);

    static void noteToName(uint8_t note, char* buf, size_t bufSize);

private:
#if defined(USE_USB_MIDI)
    bool pollUsb(MidiMessage& out);
#endif
    bool pollDin(MidiMessage& out);

    static bool decodeRealTime(uint8_t b, MidiMessage& out);
    static bool decodeChannelMessage(uint8_t status, uint8_t ch,
                                     uint8_t d1, uint8_t d2, MidiMessage& out);

#if defined(USE_USB_MIDI)
    USBMIDI usbMidi_;
#endif
    uint8_t runningStatus_ = 0;
    uint8_t dataBytes_[2]  = {0, 0};
    uint8_t dataIndex_     = 0;
};
