#pragma once

#include <Arduino.h>
#include "pins.h"

#if defined(USE_USB_MIDI)
#include <FS.h>
#include "USB.h"
#include "USBMIDI.h"
#endif

// ============================================================================
// Abstract MIDI Transport (USB-MIDI on breadboard, DIN-5 UART1 on PCB V1.0)
// Supports Note On/Off + System Real-Time (Clock 0xF8, Start 0xFA, Continue 0xFB, Stop 0xFC)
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

    Type type       = Type::NONE;
    uint8_t channel = 1;  // 1..16
    uint8_t note    = 0;  // 0..127 (or CC number / Pitch Bend LSB)
    uint8_t vel     = 0;  // 0..127 (or CC value  / Pitch Bend MSB)
};

class MidiTransport {
public:
    void begin() {
#if defined(USE_USB_MIDI)
        USB.productName("ESP32-S3 Arpeggiator");
        USB.manufacturerName("DIY Synth");
        usbMidi_.begin();
        USB.begin();
#else
        Serial1.begin(MIDI_BAUD_RATE, SERIAL_8N1, PIN_MIDI_IN, PIN_MIDI_OUT);
#endif
    }

    void sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel = 1) {
        note &= 0x7F;
        velocity &= 0x7F;
        const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
#if defined(USE_USB_MIDI)
        usbMidi_.noteOn(note, velocity, ch);
#else
        const uint8_t msg[3] = {
            static_cast<uint8_t>(0x90 | ((ch - 1) & 0x0F)),
            note,
            velocity
        };
        Serial1.write(msg, 3);
#endif
    }

    void sendNoteOff(uint8_t note, uint8_t velocity = 0, uint8_t channel = 1) {
        note &= 0x7F;
        velocity &= 0x7F;
        const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
#if defined(USE_USB_MIDI)
        usbMidi_.noteOff(note, velocity, ch);
#else
        const uint8_t msg[3] = {
            static_cast<uint8_t>(0x80 | ((ch - 1) & 0x0F)),
            note,
            velocity
        };
        Serial1.write(msg, 3);
#endif
    }

    // Send Control Change (0xB0): controller (0..127), value (0..127)
    void sendControlChange(uint8_t controller, uint8_t value, uint8_t channel = 1) {
        controller &= 0x7F;
        value &= 0x7F;
        const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
        const uint8_t status = static_cast<uint8_t>(0xB0 | ((ch - 1) & 0x0F));
#if defined(USE_USB_MIDI)
        midiEventPacket_t pkt = { 0x0B, status, controller, value };
        usbMidi_.writePacket(&pkt);
#else
        const uint8_t msg[3] = { status, controller, value };
        Serial1.write(msg, 3);
#endif
    }

    // Send Pitch Bend (0xE0): raw 7-bit LSB and MSB (center = LSB 0, MSB 64 -> 8192)
    void sendPitchBend(uint8_t lsb, uint8_t msb, uint8_t channel = 1) {
        lsb &= 0x7F;
        msb &= 0x7F;
        const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
        const uint8_t status = static_cast<uint8_t>(0xE0 | ((ch - 1) & 0x0F));
#if defined(USE_USB_MIDI)
        midiEventPacket_t pkt = { 0x0E, status, lsb, msb };
        usbMidi_.writePacket(&pkt);
#else
        const uint8_t msg[3] = { status, lsb, msb };
        Serial1.write(msg, 3);
#endif
    }

    // Send a 1-byte System Real-Time message (0xF8 Clock, 0xFA Start, 0xFB Continue, 0xFC Stop)
    void sendRealTime(uint8_t rtByte) {
#if defined(USE_USB_MIDI)
        midiEventPacket_t pkt = { 0x0F, rtByte, 0, 0 };
        usbMidi_.writePacket(&pkt);
#else
        Serial1.write(rtByte);
#endif
    }

    // Soft-Thru for external clock (DIN-5 only, avoids echoing clock back to a DAW over USB)
    void forwardExternalRealTime(uint8_t rtByte) {
#if !defined(USE_USB_MIDI)
        Serial1.write(rtByte);
#else
        (void)rtByte;
#endif
    }

    // Non-blocking poll: returns true if a Note or Real-Time Clock message was received.
    bool poll(MidiMessage& out) {
        out = MidiMessage{};

#if defined(USE_USB_MIDI)
        midiEventPacket_t pkt = {0, 0, 0, 0};
        while (usbMidi_.readPacket(&pkt)) {
            if (pkt.byte1 >= 0xF8) {
                if (decodeRealTime(pkt.byte1, out)) {
                    return true;
                }
                continue;
            }

            const uint8_t status = pkt.byte1 & 0xF0;
            const uint8_t ch     = (pkt.byte1 & 0x0F) + 1;
            const uint8_t d1     = pkt.byte2 & 0x7F;
            const uint8_t d2     = pkt.byte3 & 0x7F;

            if (status == 0x90 && d2 > 0) {
                out.type    = MidiMessage::Type::NOTE_ON;
                out.channel = ch;
                out.note    = d1;
                out.vel     = d2;
                return true;
            }
            if (status == 0x80 || (status == 0x90 && d2 == 0)) {
                out.type    = MidiMessage::Type::NOTE_OFF;
                out.channel = ch;
                out.note    = d1;
                out.vel     = d2;
                return true;
            }
            if (status == 0xB0) {
                out.type    = MidiMessage::Type::CONTROL_CHANGE;
                out.channel = ch;
                out.note    = d1;
                out.vel     = d2;
                return true;
            }
            if (status == 0xE0) {
                out.type    = MidiMessage::Type::PITCH_BEND;
                out.channel = ch;
                out.note    = d1;
                out.vel     = d2;
                return true;
            }
        }
        return false;
#else
        while (Serial1.available() > 0) {
            const uint8_t b = static_cast<uint8_t>(Serial1.read());

            // Real-Time messages (0xF8..0xFF) can appear anywhere without breaking running status
            if (b >= 0xF8) {
                if (decodeRealTime(b, out)) {
                    return true;
                }
                continue;
            }

            if (b & 0x80) {
                runningStatus_ = (b < 0xF0) ? b : 0;
                dataIndex_ = 0;
                continue;
            }

            const uint8_t status = runningStatus_ & 0xF0;
            if (status != 0x80 && status != 0x90 && status != 0xB0 && status != 0xE0) {
                continue;
            }

            dataBytes_[dataIndex_++] = b & 0x7F;
            if (dataIndex_ >= 2) {
                dataIndex_ = 0;
                const uint8_t ch = (runningStatus_ & 0x0F) + 1;
                const uint8_t d1 = dataBytes_[0];
                const uint8_t d2 = dataBytes_[1];

                if (status == 0x90 && d2 > 0) {
                    out.type    = MidiMessage::Type::NOTE_ON;
                    out.channel = ch;
                    out.note    = d1;
                    out.vel     = d2;
                    return true;
                }
                if (status == 0x80 || (status == 0x90 && d2 == 0)) {
                    out.type    = MidiMessage::Type::NOTE_OFF;
                    out.channel = ch;
                    out.note    = d1;
                    out.vel     = d2;
                    return true;
                }
                if (status == 0xB0) {
                    out.type    = MidiMessage::Type::CONTROL_CHANGE;
                    out.channel = ch;
                    out.note    = d1;
                    out.vel     = d2;
                    return true;
                }
                if (status == 0xE0) {
                    out.type    = MidiMessage::Type::PITCH_BEND;
                    out.channel = ch;
                    out.note    = d1;
                    out.vel     = d2;
                    return true;
                }
            }
        }
        return false;
#endif
    }

    static void noteToName(uint8_t note, char* buf, size_t bufSize) {
        static const char* const NAMES[12] = {
            "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
        };
        const int octave = (static_cast<int>(note) / 12) - 1;
        snprintf(buf, bufSize, "%s%d", NAMES[note % 12], octave);
    }

private:
    static bool decodeRealTime(uint8_t b, MidiMessage& out) {
        switch (b) {
            case 0xF8: out.type = MidiMessage::Type::CLOCK;    return true;
            case 0xFA: out.type = MidiMessage::Type::START;    return true;
            case 0xFB: out.type = MidiMessage::Type::CONTINUE; return true;
            case 0xFC: out.type = MidiMessage::Type::STOP;     return true;
            default:   return false;
        }
    }

#if defined(USE_USB_MIDI)
    USBMIDI usbMidi_;
#else
    uint8_t runningStatus_ = 0;
    uint8_t dataBytes_[2]  = {0, 0};
    uint8_t dataIndex_     = 0;
#endif
};
