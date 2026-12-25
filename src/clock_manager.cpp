#include "clock_manager.h"

namespace {

void dispatchSyncedStep(AppContext& ctx, uint32_t nowUs, uint32_t stepUs) {
    if (ctx.currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        ctx.testArp.triggerStep(nowUs, stepUs, ctx.midi, true);
        if (ctx.testArp.isPlaying() && ctx.testArp.lastPlayedNote() != ctx.testView.outLastNote) {
            ctx.testView.outLastNote = ctx.testArp.lastPlayedNote();
            ctx.uiDirty = true;
        }
    } else if (!isSystemScreen(ctx.currentScreen)) {
        if (ctx.currentMode == DeviceMode::ARP) {
            ctx.arp.triggerStep(nowUs, stepUs, ctx.midi, true);
        } else if (ctx.seq.triggerStep(nowUs, stepUs, ctx.midi, true)) {
            ctx.uiDirty = true;
        }
    }
}

void schedule24PPQNStep(AppContext& ctx, uint32_t nowUs,
                        uint8_t tickInQuarter, uint32_t quarterUs) {
    const uint8_t ticksPerStep = divisionToTicks(ctx.clockDiv);
    if ((tickInQuarter % ticksPerStep) != 0U) {
        return;
    }

    const bool isTriplet      = (ticksPerStep == 8 || ticksPerStep == 4);
    const uint32_t baseStepUs = (quarterUs * static_cast<uint32_t>(ticksPerStep)) / 24UL;
    const uint32_t pairUs     = baseStepUs * 2UL;
    const uint8_t stepInBeat  = tickInQuarter / ticksPerStep;
    const bool isEvenStep     = ((stepInBeat & 1U) == 0U);

    if (isTriplet || ctx.swingPercent <= 50) {
        ctx.clock.extSwingPending = false;
        dispatchSyncedStep(ctx, nowUs, baseStepUs);
        return;
    }

    const uint32_t evenUs = (pairUs * static_cast<uint32_t>(ctx.swingPercent)) / 100UL;
    const uint32_t oddUs  = pairUs - evenUs;
    if (isEvenStep) {
        ctx.clock.extSwingPending = false;
        dispatchSyncedStep(ctx, nowUs, evenUs);
    } else {
        const uint32_t delayUs = (pairUs * static_cast<uint32_t>(ctx.swingPercent - 50)) / 100UL;
        ctx.clock.extSwingFireUs  = nowUs + delayUs;
        ctx.clock.extSwingStepUs  = oddUs;
        ctx.clock.extSwingPending = true;
    }
}

void servicePendingSwingAndGateOffs(AppContext& ctx, uint32_t nowUs) {
    if (ctx.clock.extSwingPending &&
        static_cast<int32_t>(nowUs - ctx.clock.extSwingFireUs) >= 0) {
        ctx.clock.extSwingPending = false;
        dispatchSyncedStep(ctx, nowUs, ctx.clock.extSwingStepUs);
    }
    ctx.arp.updateGateOff(nowUs, ctx.midi);
    ctx.seq.updateGateOff(nowUs, ctx.midi);
    ctx.testArp.updateGateOff(nowUs, ctx.midi);
}

void launchArmedSeqOnBeatOne(AppContext& ctx, LedController& leds, uint32_t nowUs,
                             bool sendMidiStart, bool syncInternalClock) {
    if (!ctx.launchArmed || isSystemScreen(ctx.currentScreen) ||
        ctx.currentMode != DeviceMode::SEQ || ctx.seq.length() == 0) {
        return;
    }
    ctx.launchArmed = false;
    ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
    if (sendMidiStart) {
        ctx.midi.sendRealTime(0xFA);
    }
    ctx.seq.setPlaying(true, ctx.midi, nowUs, true, syncInternalClock);
    leds.syncStatus(ctx);
    ctx.uiDirty = true;
}

void updateMasterClock(AppContext& ctx, LedController& leds, uint32_t nowUs) {
    servicePendingSwingAndGateOffs(ctx, nowUs);

    const uint32_t quarterUs = 60000000UL / ctx.bpm;
    const uint32_t tickUs    = quarterUs / 24UL;
    if (static_cast<int32_t>(nowUs - ctx.clock.nextMasterTickUs) < 0) {
        return;
    }

    ctx.clock.nextMasterTickUs = ((nowUs - ctx.clock.nextMasterTickUs) >= (tickUs * 4UL))
                                     ? (nowUs + tickUs)
                                     : (ctx.clock.nextMasterTickUs + tickUs);

    if (ctx.clock.masterTickCount == 0) {
        const bool isBeatOne = (ctx.clock.intBarBeat == 0);
        if (isBeatOne) {
            launchArmedSeqOnBeatOne(ctx, leds, nowUs, true, false);
        }
        ctx.midi.sendRealTime(0xF8);
        leds.triggerTempoPulse(nowUs, isBeatOne);
        if (ctx.currentMode == DeviceMode::ARP && ctx.arp.hasQueuedChord() &&
            (ctx.settings.launchQuant == LaunchQuantize::NEXT_BEAT || isBeatOne)) {
            if (ctx.arp.applyQueuedChord()) {
                ctx.uiDirty = true;
            }
        }
        ctx.clock.intBarBeat = (ctx.clock.intBarBeat + 1U) % 4U;
    } else {
        ctx.midi.sendRealTime(0xF8);
    }

    schedule24PPQNStep(ctx, nowUs, ctx.clock.masterTickCount, quarterUs);
    ctx.clock.masterTickCount = (ctx.clock.masterTickCount + 1U) % 24U;
}

}  // namespace

void handleExternalClockTick(AppContext& ctx, LedController& leds, uint32_t nowUs) {
    ctx.midi.forwardExternalRealTime(0xF8);
    if (ctx.settings.clockMode != ClockMode::EXT_MIDI) {
        return;
    }

    ctx.clock.lastExtTickUs = nowUs;
    if (!ctx.clock.extClockActive) {
        ctx.clock.extClockActive = true;
        ctx.uiDirty = true;
    }

    if (ctx.clock.extTickCount == 0) {
        const bool isBeatOne = (ctx.clock.extBarBeat == 0);
        leds.triggerTempoPulse(nowUs, isBeatOne);

        if (ctx.currentMode == DeviceMode::ARP && ctx.arp.hasQueuedChord() &&
            (ctx.settings.launchQuant == LaunchQuantize::NEXT_BEAT || isBeatOne)) {
            if (ctx.arp.applyQueuedChord()) {
                ctx.uiDirty = true;
            }
        }

        if (ctx.launchArmed && !isSystemScreen(ctx.currentScreen)) {
            if (ctx.currentMode == DeviceMode::ARP) {
                if (ctx.settings.launchQuant == LaunchQuantize::NEXT_BEAT || isBeatOne) {
                    ctx.launchArmed = false;
                    ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
                    ctx.arp.resetPattern();
                    ctx.arp.setPlaying(true, ctx.midi, nowUs);
                    leds.syncStatus(ctx);
                    ctx.uiDirty = true;
                }
            } else {
                // REC+PLAY always waits for Beat 1 (start of bar) and at least 1 recorded step
                const bool beatMatches = ctx.seq.isRecording()
                                             ? isBeatOne
                                             : (ctx.settings.launchQuant == LaunchQuantize::NEXT_BEAT ||
                                                isBeatOne);
                if (beatMatches && ctx.seq.length() > 0) {
                    ctx.launchArmed = false;
                    ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
                    ctx.seq.setPlaying(true, ctx.midi, nowUs, true);
                    leds.syncStatus(ctx);
                    ctx.uiDirty = true;
                }
            }
        }

        ctx.clock.extBarBeat = (ctx.clock.extBarBeat + 1U) % 4U;

        if (ctx.clock.lastExtQuarterUs != 0) {
            const uint32_t qDt = nowUs - ctx.clock.lastExtQuarterUs;
            if (qDt >= 200000UL && qDt <= 2000000UL) {
                ctx.clock.smoothQuarterUs = ctx.clock.extQuarterValid
                                                ? ((ctx.clock.smoothQuarterUs * 3UL + qDt) / 4UL)
                                                : qDt;
                ctx.clock.extQuarterValid = true;
                const uint16_t measured   = static_cast<uint16_t>(constrain(
                    (60000000UL + (ctx.clock.smoothQuarterUs / 2UL)) / ctx.clock.smoothQuarterUs,
                    30UL, 300UL));
                if (measured != ctx.clock.extMeasuredBpm) {
                    ctx.clock.extMeasuredBpm = measured;
                    ctx.uiDirty = true;
                }
            }
        }
        ctx.clock.lastExtQuarterUs = nowUs;
    }

    schedule24PPQNStep(ctx, nowUs, ctx.clock.extTickCount, ctx.clock.smoothQuarterUs);
    ctx.clock.extTickCount = (ctx.clock.extTickCount + 1U) % 24U;
}

void handleExternalTransport(AppContext& ctx, LedController& leds,
                             MidiMessage::Type type, uint32_t nowUs) {
    if (type == MidiMessage::Type::START) {
        ctx.midi.forwardExternalRealTime(0xFA);
        if (ctx.settings.clockMode != ClockMode::EXT_MIDI) return;
        ctx.clock.extTickCount     = 0;
        ctx.clock.extBarBeat       = 0;
        ctx.clock.extSwingPending  = false;
        ctx.clock.lastExtQuarterUs = 0;
        ctx.clock.extQuarterValid  = false;
        if (!isSystemScreen(ctx.currentScreen)) {
            ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
            if (ctx.currentMode == DeviceMode::ARP) {
                ctx.launchArmed = false;
                ctx.arp.resetPattern();
                ctx.arp.setPlaying(true, ctx.midi, nowUs);
            } else if (ctx.seq.isRecording()) {
                if (ctx.seq.isPlaying() || (ctx.launchArmed && ctx.seq.length() > 0)) {
                    ctx.launchArmed = false;
                    ctx.seq.setPlaying(true, ctx.midi, nowUs, true);
                }
            } else {
                ctx.launchArmed = false;
                ctx.seq.setPlaying(true, ctx.midi, nowUs, true);
            }
            leds.syncStatus(ctx);
            ctx.uiDirty = true;
        } else {
            ctx.launchArmed = false;
        }
    } else if (type == MidiMessage::Type::CONTINUE) {
        ctx.midi.forwardExternalRealTime(0xFB);
        if (ctx.settings.clockMode != ClockMode::EXT_MIDI) return;
        ctx.clock.extSwingPending = false;
        ctx.launchArmed           = false;
        if (!isSystemScreen(ctx.currentScreen)) {
            ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
            if (ctx.currentMode == DeviceMode::ARP) {
                ctx.arp.setPlaying(true, ctx.midi, nowUs);
            } else if (!ctx.seq.isRecording() || ctx.seq.isPlaying()) {
                ctx.seq.setPlaying(true, ctx.midi, nowUs, false);
            }
            leds.syncStatus(ctx);
            ctx.uiDirty = true;
        }
    } else if (type == MidiMessage::Type::STOP) {
        ctx.midi.forwardExternalRealTime(0xFC);
        if (ctx.settings.clockMode != ClockMode::EXT_MIDI) return;
        ctx.clock.extSwingPending = false;
        ctx.launchArmed           = false;
        if (!isSystemScreen(ctx.currentScreen)) {
            if (ctx.currentMode == DeviceMode::ARP) {
                ctx.arp.setPlaying(false, ctx.midi, nowUs);
            } else {
                ctx.seq.setPlaying(false, ctx.midi, nowUs);
            }
            leds.syncStatus(ctx);
            ctx.uiDirty = true;
        }
    }
}

void updateClockAndEngines(AppContext& ctx, LedController& leds, uint32_t nowUs) {
    bool beatPulse = false;

    if (ctx.settings.clockMode == ClockMode::EXT_MIDI) {
        servicePendingSwingAndGateOffs(ctx, nowUs);
        if (ctx.clock.extClockActive && (nowUs - ctx.clock.lastExtTickUs) > 500000UL) {
            ctx.clock.extClockActive   = false;
            ctx.clock.extQuarterValid  = false;
            ctx.clock.lastExtQuarterUs = 0;
            ctx.clock.extSwingPending  = false;
            ctx.uiDirty                = true;
        }
    } else if (ctx.settings.clockMode == ClockMode::INT_MASTER) {
        updateMasterClock(ctx, leds, nowUs);
    } else if (ctx.currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        beatPulse = ctx.testArp.update(nowUs, ctx.midi);
        if (ctx.testArp.isPlaying() && ctx.testArp.lastPlayedNote() != ctx.testView.outLastNote) {
            ctx.testView.outLastNote = ctx.testArp.lastPlayedNote();
            ctx.uiDirty = true;
        }
    } else if (!isSystemScreen(ctx.currentScreen)) {
        if (ctx.currentMode == DeviceMode::ARP) {
            const bool hadQueued = ctx.arp.hasQueuedChord();
            beatPulse = ctx.arp.update(nowUs, ctx.midi, true);
            if (hadQueued && !ctx.arp.hasQueuedChord()) {
                ctx.uiDirty = true;
            }
        } else {
            uint32_t stepUs = 0;
            bool isQuarterBeat = false;
            if (ctx.seq.pollInternalStep(nowUs, ctx.midi, stepUs, isQuarterBeat)) {
                beatPulse = isQuarterBeat;
                if (isQuarterBeat && ctx.clock.intBarBeat == 0) {
                    launchArmedSeqOnBeatOne(ctx, leds, nowUs, false, false);
                }
                if (ctx.seq.triggerStep(nowUs, stepUs, ctx.midi, true)) {
                    ctx.uiDirty = true;
                }
            }
        }
    } else {
        beatPulse = ctx.arp.update(nowUs, ctx.midi, false);
    }

    if (beatPulse) {
        leds.triggerTempoPulse(nowUs, ctx.clock.intBarBeat == 0);
        ctx.clock.intBarBeat = (ctx.clock.intBarBeat + 1U) % 4U;
    }
    leds.updateTempoOff(nowUs);
}
