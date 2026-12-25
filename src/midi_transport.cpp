#include "midi_transport.h"

#include <driver/gpio.h>

void MidiTransport::begin() {
    // Always enable DIN-5 UART1; pull-up on RX prevents floating-pin noise
    // when the optocoupler / DIN-5 input is not yet populated or connected.
    Serial1.begin(MIDI_BAUD_RATE, SERIAL_8N1, PIN_MIDI_IN, PIN_MIDI_OUT);
    gpio_pulldown_dis(static_cast<gpio_num_t>(PIN_MIDI_IN));
    gpio_pullup_en(static_cast<gpio_num_t>(PIN_MIDI_IN));

#if defined(USE_USB_MIDI)
    USB.productName("ESP32-S3 Arpeggiator");
    USB.manufacturerName("DIY Synth");
    usbMidi_.begin();
    USB.begin();
#endif
}

void MidiTransport::sendNoteOn(uint8_t note, uint8_t velocity, uint8_t channel) {
    note &= 0x7F;
    velocity &= 0x7F;
    const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));

    const uint8_t msg[3] = {
        static_cast<uint8_t>(0x90 | ((ch - 1) & 0x0F)),
        note,
        velocity
    };
    Serial1.write(msg, 3);

#if defined(USE_USB_MIDI)
    usbMidi_.noteOn(note, velocity, ch);
#endif
}

void MidiTransport::sendNoteOff(uint8_t note, uint8_t velocity, uint8_t channel) {
    note &= 0x7F;
    velocity &= 0x7F;
    const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));

    const uint8_t msg[3] = {
        static_cast<uint8_t>(0x80 | ((ch - 1) & 0x0F)),
        note,
        velocity
    };
    Serial1.write(msg, 3);

#if defined(USE_USB_MIDI)
    usbMidi_.noteOff(note, velocity, ch);
#endif
}

void MidiTransport::sendControlChange(uint8_t controller, uint8_t value, uint8_t channel) {
    controller &= 0x7F;
    value &= 0x7F;
    const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
    const uint8_t status = static_cast<uint8_t>(0xB0 | ((ch - 1) & 0x0F));

    const uint8_t msg[3] = { status, controller, value };
    Serial1.write(msg, 3);

#if defined(USE_USB_MIDI)
    midiEventPacket_t pkt = { 0x0B, status, controller, value };
    usbMidi_.writePacket(&pkt);
#endif
}

void MidiTransport::sendPitchBend(uint8_t lsb, uint8_t msb, uint8_t channel) {
    lsb &= 0x7F;
    msb &= 0x7F;
    const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
    const uint8_t status = static_cast<uint8_t>(0xE0 | ((ch - 1) & 0x0F));

    const uint8_t msg[3] = { status, lsb, msb };
    Serial1.write(msg, 3);

#if defined(USE_USB_MIDI)
    midiEventPacket_t pkt = { 0x0E, status, lsb, msb };
    usbMidi_.writePacket(&pkt);
#endif
}

void MidiTransport::sendRealTime(uint8_t rtByte) {
    Serial1.write(rtByte);

#if defined(USE_USB_MIDI)
    midiEventPacket_t pkt = { 0x0F, rtByte, 0, 0 };
    usbMidi_.writePacket(&pkt);
#endif
}

void MidiTransport::forwardExternalRealTime(uint8_t rtByte) {
    // Forward to DIN-5 OUT only so DAW clock over USB syncs downstream DIN gear
    // without echoing back into the DAW over USB.
    Serial1.write(rtByte);
}

bool MidiTransport::poll(MidiMessage& out) {
    out = MidiMessage{};

#if defined(USE_USB_MIDI)
    if (pollUsb(out)) {
        out.source = MidiMessage::Source::USB;
        return true;
    }
#endif
    if (pollDin(out)) {
        out.source = MidiMessage::Source::DIN;
        return true;
    }
    return false;
}

#if defined(USE_USB_MIDI)
bool MidiTransport::pollUsb(MidiMessage& out) {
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

        if (decodeChannelMessage(status, ch, d1, d2, out)) {
            return true;
        }
    }
    return false;
}
#endif

bool MidiTransport::pollDin(MidiMessage& out) {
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
            if (decodeChannelMessage(status, ch, dataBytes_[0], dataBytes_[1], out)) {
                return true;
            }
        }
    }
    return false;
}

void MidiTransport::noteToName(uint8_t note, char* buf, size_t bufSize) {
    static const char* const NAMES[12] = {
        "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
    };
    const int octave = (static_cast<int>(note) / 12) - 1;
    snprintf(buf, bufSize, "%s%d", NAMES[note % 12], octave);
}

bool MidiTransport::decodeRealTime(uint8_t b, MidiMessage& out) {
    switch (b) {
        case 0xF8: out.type = MidiMessage::Type::CLOCK;    return true;
        case 0xFA: out.type = MidiMessage::Type::START;    return true;
        case 0xFB: out.type = MidiMessage::Type::CONTINUE; return true;
        case 0xFC: out.type = MidiMessage::Type::STOP;     return true;
        default:   return false;
    }
}

bool MidiTransport::decodeChannelMessage(uint8_t status, uint8_t ch,
                                         uint8_t d1, uint8_t d2, MidiMessage& out) {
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
    return false;
}
