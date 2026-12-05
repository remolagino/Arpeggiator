#pragma once

#include <Arduino.h>
#include "midi_transport.h"

// ============================================================================
// Active Pass-Through Note Tracker (prevents stuck notes on PLAY / mode switch)
// ============================================================================

class PassThruTracker {
public:
    static constexpr uint8_t MAX_NOTES = 16;

    void noteOn(uint8_t note, uint8_t vel, uint8_t channel, MidiTransport& midi) {
        midi.sendNoteOn(note, vel, channel);
        for (uint8_t i = 0; i < count_; ++i) {
            if (notes_[i] == note) {
                return;
            }
        }
        if (count_ < MAX_NOTES) {
            notes_[count_++] = note;
        }
    }

    void noteOff(uint8_t note, uint8_t vel, uint8_t channel, MidiTransport& midi) {
        midi.sendNoteOff(note, vel, channel);
        for (uint8_t i = 0; i < count_; ++i) {
            if (notes_[i] == note) {
                for (uint8_t j = i; j + 1 < count_; ++j) {
                    notes_[j] = notes_[j + 1];
                }
                --count_;
                return;
            }
        }
    }

    void allNotesOff(uint8_t channel, MidiTransport& midi) {
        for (uint8_t i = 0; i < count_; ++i) {
            midi.sendNoteOff(notes_[i], 0, channel);
        }
        count_ = 0;
    }

private:
    uint8_t notes_[MAX_NOTES] = {};
    uint8_t count_ = 0;
};
