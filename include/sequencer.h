#pragma once

#include <Arduino.h>
#include "midi_transport.h"

// ============================================================================
// Step Sequencer Engine (Mono & Duophonic, up to 64 steps, REST & TIE/Glide,
// Non-blocking micros() 16th-note clock, live Gate % + LEGATO)
// ============================================================================

struct SeqStep {
    static constexpr uint8_t MAX_VOICES = 2;  // Mono (1) or Duophonic (2)

    bool isRest       = true;
    bool tieToNext    = false;
    uint8_t noteCount = 0;
    uint8_t notes[MAX_VOICES] = {0, 0};
    uint8_t velocity  = 100;
};

class StepSequencer {
public:
    static constexpr uint8_t MAX_STEPS  = 64;
    static constexpr uint8_t MAX_VOICES = SeqStep::MAX_VOICES;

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

    bool isPlaying() const { return playing_; }
    bool isRecording() const { return recording_; }
    uint8_t length() const { return length_; }
    uint8_t fixedLength() const { return fixedLength_; }
    uint8_t loopLength() const { return (fixedLength_ > 0) ? fixedLength_ : length_; }
    uint8_t currentStep() const { return playStep_; }  // 0-based
    int8_t transposeSemitones() const { return transposeSemitones_; }
    bool lastRecordedStepIsTied() const {
        return (length_ > 0) ? steps_[length_ - 1].tieToNext : false;
    }

    // 0 = free LOOP mode (loops on recorded length); >0 = fixed step count (pads unfilled steps with rests)
    void setFixedLength(uint8_t steps) {
        fixedLength_ = (steps <= MAX_STEPS) ? steps : MAX_STEPS;
        const uint8_t eff = loopLength();
        if (eff > 0 && playStep_ >= eff) {
            playStep_ %= eff;
        }
    }

    void setRecording(bool rec, MidiTransport& midi) {
        (void)midi;
        if (rec == recording_) {
            return;
        }
        recording_ = rec;
        resetPendingRecStep();
        if (recording_) {
            // Reset live transpose so newly appended notes match the stored base pitch
            transposeSemitones_ = 0;
        }
    }

    void setPlaying(bool play, MidiTransport& midi, uint32_t nowUs,
                    bool resetToStart = true, bool syncInternalClock = true) {
        if (play && length_ == 0) {
            playing_ = false;
            return;
        }
        if (play == playing_ && !resetToStart) {
            return;
        }
        playing_ = play;
        if (playing_) {
            if (resetToStart) {
                playStep_ = 0;
                lastDisplayedStep_ = 0;
                prevStepTied_ = false;
                if (syncInternalClock) {
                    clockStepCount_ = 0;
                }
            }
            if (syncInternalClock) {
                nextStepUs_ = nowUs;  // Start immediately when internal clock is active
            }
        } else {
            allNotesOff(midi);
            prevStepTied_ = false;
        }
    }

    void clear(MidiTransport& midi) {
        allNotesOff(midi);
        playing_ = false;
        length_ = 0;
        playStep_ = 0;
        lastDisplayedStep_ = 0;
        rootNote_ = -1;
        transposeSemitones_ = 0;
        prevStepTied_ = false;
        resetPendingRecStep();
    }

    // Live transpose during playback relative to the sequence's first non-rest note.
    // Does not restart playback; active sounding notes remain safely tracked for Note Off.
    void transposeToNote(uint8_t note) {
        if (rootNote_ < 0) {
            return;
        }
        transposeSemitones_ = static_cast<int8_t>(
            static_cast<int16_t>(note) - static_cast<int16_t>(rootNote_));
    }

    // Call during REC mode when a MIDI Note On arrives (supports 1-note mono or 2-note duo chord)
    void recordNoteOn(uint8_t note, uint8_t velocity) {
        const uint8_t recLimit = (fixedLength_ > 0) ? fixedLength_ : MAX_STEPS;
        if (!recording_ || length_ >= recLimit) {
            return;
        }

        // Track physically held keys so we commit the step when all keys are released
        bool alreadyHeld = false;
        for (uint8_t i = 0; i < recHeldCount_; ++i) {
            if (recHeldNotes_[i] == note) {
                alreadyHeld = true;
                break;
            }
        }
        if (!alreadyHeld && recHeldCount_ < 8) {
            recHeldNotes_[recHeldCount_++] = note;
        }

        // Capture up to 2 distinct notes for this step (mono / duophonic)
        for (uint8_t i = 0; i < recStepNoteCount_; ++i) {
            if (recStepNotes_[i] == note) {
                return;
            }
        }
        if (recStepNoteCount_ < MAX_VOICES) {
            recStepNotes_[recStepNoteCount_++] = note;
            recStepVelocity_ = (velocity > 0) ? velocity : 100;
        }
    }

    // Returns true if a step was committed on key release
    bool recordNoteOff(uint8_t note) {
        if (!recording_) {
            return false;
        }

        for (uint8_t i = 0; i < recHeldCount_; ++i) {
            if (recHeldNotes_[i] == note) {
                for (uint8_t j = i; j + 1 < recHeldCount_; ++j) {
                    recHeldNotes_[j] = recHeldNotes_[j + 1];
                }
                --recHeldCount_;
                break;
            }
        }

        // Commit the step once all fingers are lifted
        const uint8_t recLimit = (fixedLength_ > 0) ? fixedLength_ : MAX_STEPS;
        if (recHeldCount_ == 0 && recStepNoteCount_ > 0 && length_ < recLimit) {
            SeqStep& s = steps_[length_++];
            s.isRest    = false;
            s.tieToNext = false;
            s.noteCount = recStepNoteCount_;
            s.velocity  = recStepVelocity_;
            for (uint8_t i = 0; i < recStepNoteCount_; ++i) {
                s.notes[i] = recStepNotes_[i];
            }
            if (rootNote_ < 0) {
                // Use the lowest note of the first non-rest step as the transpose root
                uint8_t lowest = s.notes[0];
                for (uint8_t i = 1; i < s.noteCount; ++i) {
                    if (s.notes[i] < lowest) lowest = s.notes[i];
                }
                rootNote_ = lowest;
            }
            resetPendingRecStep();
            return true;
        }
        return false;
    }

    // Insert a REST step while recording
    bool recordRest() {
        const uint8_t recLimit = (fixedLength_ > 0) ? fixedLength_ : MAX_STEPS;
        if (!recording_ || length_ >= recLimit) {
            return false;
        }
        resetPendingRecStep();
        SeqStep& s = steps_[length_++];
        s.isRest    = true;
        s.tieToNext = false;
        s.noteCount = 0;
        return true;
    }

    // Tie the previous recorded step to the next step (glide / sustain)
    bool toggleTieOnLastStep() {
        if (!recording_ || length_ == 0) {
            return false;
        }
        SeqStep& prev = steps_[length_ - 1];
        if (prev.isRest) {
            return false;
        }
        prev.tieToNext = !prev.tieToNext;
        return true;
    }

    void allNotesOff(MidiTransport& midi) {
        for (uint8_t i = 0; i < activeCount_; ++i) {
            midi.sendNoteOff(activeNotes_[i], 0, midiChannel_);
        }
        activeCount_ = 0;
        gateOffPending_ = false;
    }

    void updateGateOff(uint32_t nowUs, MidiTransport& midi) {
        if (gateOffPending_ && static_cast<int32_t>(nowUs - gateOffUs_) >= 0) {
            allNotesOff(midi);
        }
    }

    // Trigger a single step (used by both internal clock and external 24 PPQN clock).
    // Returns true if the playhead advanced (for OLED step counter refresh).
    bool triggerStep(uint32_t nowUs, uint32_t stepUs, MidiTransport& midi, bool emitMidi = true) {
        const uint8_t loopLen = loopLength();
        if (!emitMidi || !playing_ || length_ == 0 || loopLen == 0) {
            return false;
        }

        if (playStep_ >= length_) {
            // Unfilled tail step in fixed-length mode: play as a REST
            allNotesOff(midi);
            prevStepTied_ = false;
            lastDisplayedStep_ = playStep_;
            playStep_ = (playStep_ + 1) % loopLen;
            return true;
        }

        const SeqStep& step = steps_[playStep_];
        const bool isLegato = (gatePercent_ >= 100);
        const bool holdUntilNext = isLegato || step.tieToNext;

        uint8_t stepNotes[MAX_VOICES] = {0, 0};
        for (uint8_t i = 0; i < step.noteCount; ++i) {
            stepNotes[i] = transposePitch(step.notes[i]);
        }

        if (step.isRest || step.noteCount == 0) {
            allNotesOff(midi);
            prevStepTied_ = false;
        } else if (prevStepTied_ && samePitchSet(stepNotes, step.noteCount)) {
            if (!holdUntilNext) {
                const uint32_t gateUs = (stepUs * static_cast<uint32_t>(gatePercent_)) / 100UL;
                gateOffUs_ = nowUs + gateUs;
                gateOffPending_ = true;
            } else {
                gateOffPending_ = false;
            }
            prevStepTied_ = step.tieToNext;
        } else if (prevStepTied_ || (isLegato && activeCount_ > 0)) {
            const uint8_t prevCount = activeCount_;
            uint8_t prevNotes[MAX_VOICES];
            for (uint8_t i = 0; i < prevCount; ++i) {
                prevNotes[i] = activeNotes_[i];
            }

            for (uint8_t i = 0; i < step.noteCount; ++i) {
                midi.sendNoteOn(stepNotes[i], step.velocity, midiChannel_);
            }
            for (uint8_t i = 0; i < prevCount; ++i) {
                if (!containsNote(stepNotes, step.noteCount, prevNotes[i])) {
                    midi.sendNoteOff(prevNotes[i], 0, midiChannel_);
                }
            }

            activeCount_ = step.noteCount;
            for (uint8_t i = 0; i < activeCount_; ++i) {
                activeNotes_[i] = stepNotes[i];
            }

            if (holdUntilNext) {
                gateOffPending_ = false;
            } else {
                const uint32_t gateUs = (stepUs * static_cast<uint32_t>(gatePercent_)) / 100UL;
                gateOffUs_ = nowUs + gateUs;
                gateOffPending_ = true;
            }
            prevStepTied_ = step.tieToNext;
        } else {
            if (activeCount_ > 0) {
                allNotesOff(midi);
            }
            activeCount_ = step.noteCount;
            for (uint8_t i = 0; i < activeCount_; ++i) {
                activeNotes_[i] = stepNotes[i];
                midi.sendNoteOn(activeNotes_[i], step.velocity, midiChannel_);
            }

            if (holdUntilNext) {
                gateOffPending_ = false;
            } else {
                const uint32_t gateUs = (stepUs * static_cast<uint32_t>(gatePercent_)) / 100UL;
                gateOffUs_ = nowUs + gateUs;
                gateOffPending_ = true;
            }
            prevStepTied_ = step.tieToNext;
        }

        lastDisplayedStep_ = playStep_;
        playStep_ = (playStep_ + 1) % loopLen;
        return true;
    }

    // Advance internal step clock without triggering MIDI yet so the caller can
    // launch bar-synced REC+PLAY right on Beat 1 before triggerStep() runs.
    bool pollInternalStep(uint32_t nowUs, MidiTransport& midi,
                          uint32_t& stepUsOut, bool& isQuarterNoteBeatOut) {
        stepUsOut = 0;
        isQuarterNoteBeatOut = false;

        const uint32_t quarterUs = 60000000UL / bpm_;
        const uint32_t baseStepUs = (quarterUs * static_cast<uint32_t>(ticksPerStep_)) / 24UL;
        const uint32_t pairUs = baseStepUs * 2UL;

        updateGateOff(nowUs, midi);

        if (static_cast<int32_t>(nowUs - nextStepUs_) < 0) {
            return false;
        }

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
        isQuarterNoteBeatOut = ((clockStepCount_ % stepsPerBeat) == 0U);
        ++clockStepCount_;
        stepUsOut = stepUs;
        return true;
    }

    // Call every loop() with micros() when using internal clock.
    bool update(uint32_t nowUs, MidiTransport& midi, bool emitMidi, bool& stepAdvanced) {
        stepAdvanced = false;
        uint32_t stepUs = 0;
        bool isQuarterNoteBeat = false;
        if (!pollInternalStep(nowUs, midi, stepUs, isQuarterNoteBeat)) {
            return false;
        }
        stepAdvanced = triggerStep(nowUs, stepUs, midi, emitMidi);
        return isQuarterNoteBeat;
    }

    uint8_t displayedStep() const { return lastDisplayedStep_; }

private:
    uint16_t bpm_         = 120;
    uint8_t gatePercent_  = 75;
    uint8_t swingPercent_ = 50;  // 50% = straight, 66-67% = triplet, 75% = hard swing
    uint8_t ticksPerStep_ = 12;  // 24 PPQN ticks per step (12 = 1/8 note default)
    uint8_t midiChannel_  = 1;

    bool playing_         = false;
    bool recording_       = false;
    bool prevStepTied_    = false;

    SeqStep steps_[MAX_STEPS];
    uint8_t length_            = 0;
    uint8_t fixedLength_       = 0;  // 0 = free LOOP mode; >0 = fixed step loop
    uint8_t playStep_          = 0;
    uint8_t lastDisplayedStep_ = 0;
    int16_t rootNote_          = -1;
    int8_t transposeSemitones_ = 0;

    // Currently sounding notes (1..2)
    uint8_t activeNotes_[MAX_VOICES] = {0, 0};
    uint8_t activeCount_ = 0;

    // Pending step capture during REC
    uint8_t recHeldNotes_[8] = {};
    uint8_t recHeldCount_    = 0;
    uint8_t recStepNotes_[MAX_VOICES] = {0, 0};
    uint8_t recStepNoteCount_ = 0;
    uint8_t recStepVelocity_  = 100;

    uint32_t clockStepCount_ = 0;
    uint32_t nextStepUs_     = 0;
    uint32_t gateOffUs_      = 0;
    bool gateOffPending_     = false;

    void resetPendingRecStep() {
        recHeldCount_ = 0;
        recStepNoteCount_ = 0;
        recStepVelocity_ = 100;
    }

    uint8_t transposePitch(uint8_t rawNote) const {
        int16_t shifted = static_cast<int16_t>(rawNote) + static_cast<int16_t>(transposeSemitones_);
        if (shifted < 0) shifted = 0;
        if (shifted > 127) shifted = 127;
        return static_cast<uint8_t>(shifted);
    }

    bool samePitchSet(const uint8_t* notes, uint8_t count) const {
        if (count != activeCount_) {
            return false;
        }
        for (uint8_t i = 0; i < count; ++i) {
            bool found = false;
            for (uint8_t j = 0; j < activeCount_; ++j) {
                if (activeNotes_[j] == notes[i]) {
                    found = true;
                    break;
                }
            }
            if (!found) {
                return false;
            }
        }
        return true;
    }

    static bool containsNote(const uint8_t* notes, uint8_t count, uint8_t target) {
        for (uint8_t i = 0; i < count; ++i) {
            if (notes[i] == target) {
                return true;
            }
        }
        return false;
    }
};
