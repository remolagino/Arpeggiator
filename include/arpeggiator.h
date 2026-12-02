#pragma once

#include <Arduino.h>
#include "midi_transport.h"

// ============================================================================
// Arpeggiator Engine (Non-blocking micros() clock, 7 directions, HOLD/Latch,
// Gate % + Legato glide ordering, safe mono/duophonic active note tracking)
// ============================================================================

enum class ArpDirection : uint8_t {
    UP,
    DOWN,
    UP_DOWN_EXCL,
    UP_DOWN_INCL,
    DOWN_UP_EXCL,
    DOWN_UP_INCL,
    RANDOM,
    COUNT
};

class Arpeggiator {
public:
    static constexpr uint8_t MAX_CHORD_NOTES  = 16;
    static constexpr uint8_t MAX_ACTIVE_NOTES = 2;  // mono + duophonic ready

    void setBpm(uint16_t bpm) { bpm_ = bpm; }
    void setGatePercent(uint8_t gatePercent) { gatePercent_ = gatePercent; }
    void setSwingPercent(uint8_t swingPercent) {
        swingPercent_ = constrain(swingPercent, static_cast<uint8_t>(50), static_cast<uint8_t>(75));
    }
    // ticksPerStep in 24 PPQN: 24=1/4, 12=1/8, 8=1/8T, 6=1/16, 4=1/16T, 3=1/32
    void setTicksPerStep(uint8_t ticksPerStep) {
        ticksPerStep_ = (ticksPerStep > 0 && ticksPerStep <= 24) ? ticksPerStep : 12;
    }
    void setOutputChannel(uint8_t channel, MidiTransport& midi) {
        const uint8_t ch = constrain(channel, static_cast<uint8_t>(1), static_cast<uint8_t>(16));
        if (ch != midiChannel_) {
            allNotesOff(midi);
            midiChannel_ = ch;
        }
    }
    void setDirection(ArpDirection dir) {
        if (dir != direction_) {
            direction_ = dir;
            stepIndex_ = 0;
        }
    }

    // Preload a fixed sorted chord (used by TEST -> MIDI OUT demo arpeggio)
    void loadFixedNotes(const uint8_t* notes, uint8_t count, uint8_t velocity = 100) {
        physicalCount_ = 0;
        arpCount_ = 0;
        replaceOnNextKey_ = false;
        holdEnabled_ = true;
        lastVelocity_ = velocity;
        stepIndex_ = 0;
        for (uint8_t i = 0; i < count && i < MAX_CHORD_NOTES; ++i) {
            insertSorted(arpNotes_, arpCount_, notes[i]);
        }
    }

    bool isPlaying() const { return playing_; }
    bool isHoldEnabled() const { return holdEnabled_; }
    bool hasQueuedChord() const { return hasQueuedChord_; }
    uint8_t noteCount() const { return arpCount_; }
    uint8_t queuedNoteCount() const { return queuedCount_; }
    int16_t lastPlayedNote() const { return lastPlayedNote_; }

    // 0 = instant, 1 = next beat, 2 = next bar (4 beats)
    void setChordQuantizeMode(uint8_t mode) {
        chordQuantMode_ = mode;
        if (mode == 0 && hasQueuedChord_) {
            applyQueuedChord();
        }
    }

    bool applyQueuedChord() {
        if (!hasQueuedChord_ || queuedCount_ == 0) {
            return false;
        }
        arpCount_ = queuedCount_;
        for (uint8_t i = 0; i < queuedCount_; ++i) {
            arpNotes_[i] = queuedNotes_[i];
        }
        queuedCount_ = 0;
        hasQueuedChord_ = false;
        stepIndex_ = 0;
        return true;
    }

    void setPlaying(bool play, MidiTransport& midi, uint32_t nowUs) {
        if (play == playing_) {
            return;
        }
        playing_ = play;
        if (!playing_) {
            allNotesOff(midi);
            lastPlayedNote_ = -1;
        } else {
            stepIndex_ = 0;
            clockStepCount_ = 0;
            // Trigger first step immediately on next update()
            nextStepUs_ = nowUs;
        }
    }

    void resetPattern() {
        stepIndex_ = 0;
    }

    void setHold(bool hold, MidiTransport& midi) {
        if (hold == holdEnabled_) {
            return;
        }
        holdEnabled_ = hold;
        if (!holdEnabled_) {
            hasQueuedChord_ = false;
            queuedCount_ = 0;
            // Sync arp pool back to physically held keys
            arpCount_ = physicalCount_;
            for (uint8_t i = 0; i < physicalCount_; ++i) {
                arpNotes_[i] = physicalNotes_[i];
            }
            if (arpCount_ == 0) {
                allNotesOff(midi);
                lastPlayedNote_ = -1;
            }
        } else {
            // If no physical keys are currently held, next key starts a fresh chord
            replaceOnNextKey_ = (physicalCount_ == 0);
        }
    }

    void handleNoteOn(uint8_t note, uint8_t velocity, uint32_t nowUs) {
        (void)nowUs;
        const bool wasEmpty = (arpCount_ == 0);
        lastVelocity_ = (velocity > 0) ? velocity : 100;

        insertSorted(physicalNotes_, physicalCount_, note);

        // Quantized chord queueing in HOLD mode while playing:
        // keep current chord finishing the beat/bar and swap dead-on the next beat/Beat 1.
        if (holdEnabled_ && playing_ && !wasEmpty && chordQuantMode_ > 0) {
            if (replaceOnNextKey_) {
                queuedCount_ = 0;
                hasQueuedChord_ = true;
                replaceOnNextKey_ = false;
            }
            if (hasQueuedChord_) {
                insertSorted(queuedNotes_, queuedCount_, note);
                return;
            }
        }

        if (holdEnabled_ && replaceOnNextKey_) {
            arpCount_ = 0;
            replaceOnNextKey_ = false;
            stepIndex_ = 0;
        } else if (wasEmpty) {
            stepIndex_ = 0;
        }

        insertSorted(arpNotes_, arpCount_, note);
    }

    void handleNoteOff(uint8_t note, MidiTransport& midi) {
        removeSorted(physicalNotes_, physicalCount_, note);

        if (holdEnabled_) {
            if (physicalCount_ == 0) {
                // Keep playing latched chord; next keypress will start a new chord
                replaceOnNextKey_ = true;
            }
        } else {
            removeSorted(arpNotes_, arpCount_, note);
            if (arpCount_ == 0) {
                allNotesOff(midi);
                lastPlayedNote_ = -1;
            }
        }
    }

    void allNotesOff(MidiTransport& midi) {
        for (uint8_t i = 0; i < activeCount_; ++i) {
            midi.sendNoteOff(activeNotes_[i], 0, midiChannel_);
        }
        activeCount_ = 0;
        gateOffPending_ = false;
    }

    void clearAll(MidiTransport& midi) {
        allNotesOff(midi);
        physicalCount_ = 0;
        arpCount_ = 0;
        queuedCount_ = 0;
        hasQueuedChord_ = false;
        replaceOnNextKey_ = false;
        lastPlayedNote_ = -1;
    }

    void updateGateOff(uint32_t nowUs, MidiTransport& midi) {
        if (gateOffPending_ && static_cast<int32_t>(nowUs - gateOffUs_) >= 0) {
            allNotesOff(midi);
        }
    }

    // Trigger a single 16th-note step (used by both internal clock and external 24 PPQN clock)
    void triggerStep(uint32_t nowUs, uint32_t stepUs, MidiTransport& midi, bool emitMidi = true) {
        if (!emitMidi || !playing_ || arpCount_ == 0) {
            return;
        }

        const uint8_t nextNote = pickNextNote();
        const bool isLegato = (gatePercent_ >= 100);

        if (isLegato) {
            // LEGATO: send new Note On BEFORE previous Note Off (triggers analog glide)
            if (activeCount_ > 0 && activeNotes_[0] == nextNote) {
                allNotesOff(midi);
                midi.sendNoteOn(nextNote, lastVelocity_, midiChannel_);
                activeNotes_[0] = nextNote;
                activeCount_ = 1;
            } else {
                const uint8_t prevCount = activeCount_;
                uint8_t prevNotes[MAX_ACTIVE_NOTES];
                for (uint8_t i = 0; i < prevCount; ++i) {
                    prevNotes[i] = activeNotes_[i];
                }

                midi.sendNoteOn(nextNote, lastVelocity_, midiChannel_);
                for (uint8_t i = 0; i < prevCount; ++i) {
                    midi.sendNoteOff(prevNotes[i], 0, midiChannel_);
                }
                activeNotes_[0] = nextNote;
                activeCount_ = 1;
            }
            gateOffPending_ = false;
        } else {
            if (activeCount_ > 0) {
                allNotesOff(midi);
            }
            midi.sendNoteOn(nextNote, lastVelocity_, midiChannel_);
            activeNotes_[0] = nextNote;
            activeCount_ = 1;

            const uint32_t gateUs = (stepUs * static_cast<uint32_t>(gatePercent_)) / 100UL;
            gateOffUs_ = nowUs + gateUs;
            gateOffPending_ = true;
        }

        lastPlayedNote_ = nextNote;
    }

    // Call every loop() with micros() when using internal clock.
    // Returns true on every quarter-note beat to pulse LED_TEMPO.
    bool update(uint32_t nowUs, MidiTransport& midi, bool emitMidi = true) {
        const uint32_t quarterUs = 60000000UL / bpm_;
        const uint32_t baseStepUs = (quarterUs * static_cast<uint32_t>(ticksPerStep_)) / 24UL;
        const uint32_t pairUs = baseStepUs * 2UL;

        updateGateOff(nowUs, midi);

        if (static_cast<int32_t>(nowUs - nextStepUs_) < 0) {
            return false;
        }

        // Apply swing on non-triplet divisions (pair of steps == 2 * baseStepUs)
        const bool isTriplet = (ticksPerStep_ == 8 || ticksPerStep_ == 4);
        const bool isEvenStep = ((clockStepCount_ & 1U) == 0U);
        uint32_t stepUs = baseStepUs;
        if (!isTriplet && swingPercent_ > 50) {
            const uint32_t evenUs = (pairUs * static_cast<uint32_t>(swingPercent_)) / 100UL;
            stepUs = isEvenStep ? evenUs : (pairUs - evenUs);
        }

        if ((nowUs - nextStepUs_) >= pairUs) {
            nextStepUs_ = nowUs + stepUs;
        } else {
            nextStepUs_ += stepUs;
        }

        const uint8_t stepsPerBeat = 24U / ticksPerStep_;
        const bool isQuarterNoteBeat = ((clockStepCount_ % stepsPerBeat) == 0U);
        if (isQuarterNoteBeat && hasQueuedChord_) {
            const uint8_t beatInBar = (clockStepCount_ / stepsPerBeat) % 4U;
            if (chordQuantMode_ == 1 || beatInBar == 0U) {
                applyQueuedChord();
            }
        }
        ++clockStepCount_;

        triggerStep(nowUs, stepUs, midi, emitMidi);
        return isQuarterNoteBeat;
    }

private:
    uint16_t bpm_           = 120;
    uint8_t gatePercent_    = 75;
    uint8_t swingPercent_   = 50;  // 50% = straight, 66-67% = triplet, 75% = hard swing
    uint8_t ticksPerStep_   = 12;  // 24 PPQN ticks per step (12 = 1/8 note default)
    ArpDirection direction_ = ArpDirection::UP;
    bool playing_           = true;
    bool holdEnabled_       = false;
    bool replaceOnNextKey_  = false;

    uint8_t midiChannel_    = 1;
    uint8_t lastVelocity_   = 100;
    int16_t lastPlayedNote_ = -1;

    uint8_t physicalNotes_[MAX_CHORD_NOTES] = {};
    uint8_t physicalCount_ = 0;

    uint8_t arpNotes_[MAX_CHORD_NOTES] = {};
    uint8_t arpCount_ = 0;

    uint8_t queuedNotes_[MAX_CHORD_NOTES] = {};
    uint8_t queuedCount_ = 0;
    bool hasQueuedChord_ = false;
    uint8_t chordQuantMode_ = 2;  // 0=instant, 1=next beat, 2=next bar

    uint8_t activeNotes_[MAX_ACTIVE_NOTES] = {};
    uint8_t activeCount_ = 0;

    uint32_t stepIndex_      = 0;
    uint32_t clockStepCount_ = 0;
    uint32_t nextStepUs_     = 0;
    uint32_t gateOffUs_      = 0;
    bool gateOffPending_     = false;

    static void insertSorted(uint8_t* arr, uint8_t& count, uint8_t note) {
        for (uint8_t i = 0; i < count; ++i) {
            if (arr[i] == note) {
                return;  // already present
            }
        }
        if (count >= MAX_CHORD_NOTES) {
            return;
        }
        uint8_t pos = count;
        while (pos > 0 && arr[pos - 1] > note) {
            arr[pos] = arr[pos - 1];
            --pos;
        }
        arr[pos] = note;
        ++count;
    }

    static void removeSorted(uint8_t* arr, uint8_t& count, uint8_t note) {
        for (uint8_t i = 0; i < count; ++i) {
            if (arr[i] == note) {
                for (uint8_t j = i; j + 1 < count; ++j) {
                    arr[j] = arr[j + 1];
                }
                --count;
                return;
            }
        }
    }

    uint8_t pickNextNote() {
        const uint8_t n = arpCount_;
        if (n <= 1) {
            // Advance stepIndex_ to 1 so if the rest of a chord arrives right after
            // the first finger, the next step moves on instead of repeating note 0.
            stepIndex_ = 1;
            return arpNotes_[0];
        }

        uint8_t idx = 0;
        switch (direction_) {
            case ArpDirection::UP:
                idx = stepIndex_ % n;
                break;

            case ArpDirection::DOWN:
                idx = (n - 1) - (stepIndex_ % n);
                break;

            case ArpDirection::UP_DOWN_EXCL: {
                // Sequence: 0, 1, ..., n-1, n-2, ..., 1  (period = 2*n - 2)
                const uint32_t period = static_cast<uint32_t>(2 * n - 2);
                const uint32_t pos = stepIndex_ % period;
                idx = (pos < n) ? pos : (period - pos);
                break;
            }

            case ArpDirection::UP_DOWN_INCL: {
                // Sequence: 0, 1, ..., n-1, n-1, ..., 0  (period = 2*n)
                const uint32_t period = static_cast<uint32_t>(2 * n);
                const uint32_t pos = stepIndex_ % period;
                idx = (pos < n) ? pos : (period - 1 - pos);
                break;
            }

            case ArpDirection::DOWN_UP_EXCL: {
                // Sequence: n-1, n-2, ..., 0, 1, ..., n-2  (period = 2*n - 2)
                const uint32_t period = static_cast<uint32_t>(2 * n - 2);
                const uint32_t pos = stepIndex_ % period;
                idx = (pos < n) ? (n - 1 - pos) : (pos - n + 1);
                break;
            }

            case ArpDirection::DOWN_UP_INCL: {
                // Sequence: n-1, n-2, ..., 0, 0, ..., n-1  (period = 2*n)
                const uint32_t period = static_cast<uint32_t>(2 * n);
                const uint32_t pos = stepIndex_ % period;
                idx = (pos < n) ? (n - 1 - pos) : (pos - n);
                break;
            }

            case ArpDirection::RANDOM:
                idx = static_cast<uint8_t>(esp_random() % n);
                break;

            default:
                idx = 0;
                break;
        }

        ++stepIndex_;
        return arpNotes_[idx];
    }
};
