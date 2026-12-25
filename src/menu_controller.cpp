#include "menu_controller.h"

namespace {

int32_t consumeSlowMenuSteps(AppContext& ctx, int32_t delta) {
    ctx.menuDetentAccum += delta;
    const int32_t steps = ctx.menuDetentAccum / 2;
    ctx.menuDetentAccum %= 2;
    return steps;
}

void enterSystemMenu(AppContext& ctx, LedController& leds) {
    ctx.launchArmed = false;
    ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
    ctx.arp.allNotesOff(ctx.midi);
    ctx.seq.allNotesOff(ctx.midi);
    ctx.testArp.setPlaying(false, ctx.midi, micros());
    ctx.sysSelectIsTest = false;
    ctx.currentScreen   = UiScreen::UI_SYS_SELECT;
    ctx.menuDetentAccum = 0;
    leds.syncStatus(ctx);
    ctx.markUiDirty(UiAnim::SLIDE_UP);
}

void exitSystemMenu(AppContext& ctx, LedController& leds) {
    ctx.testArp.setPlaying(false, ctx.midi, micros());
    ctx.testView.outLastNote = -1;
    ctx.currentScreen        = UiScreen::UI_GATE;
    ctx.menuDetentAccum      = 0;
    leds.syncStatus(ctx);
    ctx.markUiDirty(UiAnim::SLIDE_DOWN);
}

void enterTestHwScreen(AppContext& ctx) {
    ctx.testArp.setPlaying(false, ctx.midi, micros());
    ctx.currentScreen       = UiScreen::UI_TEST_HW;
    ctx.testView.encCounter = 0;
    snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain), "READY");
    snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "HOLD ENC TO EXIT");
}

void enterTestMidiInScreen(AppContext& ctx, LedController& leds) {
    ctx.testArp.setPlaying(false, ctx.midi, micros());
    ctx.currentScreen = UiScreen::UI_TEST_MIDI_IN;
    snprintf(ctx.testView.midiInMain, sizeof(ctx.testView.midiInMain), "WAIT...");
    snprintf(ctx.testView.midiInSub, sizeof(ctx.testView.midiInSub), "SEND MIDI NOTES");
    leds.syncStatus(ctx);
}

void enterTestMidiOutScreen(AppContext& ctx, LedController& leds) {
    ctx.currentScreen = UiScreen::UI_TEST_MIDI_OUT;
    ctx.testArp.setBpm(ctx.bpm);
    ctx.testArp.setGatePercent(ctx.gatePercent);
    ctx.testArp.setSwingPercent(ctx.swingPercent);
    ctx.testArp.setTicksPerStep(divisionToTicks(ctx.clockDiv));
    ctx.testArp.setOutputChannel(ctx.settings.midiOutChannel, ctx.midi);
    ctx.testArp.setDirection(ArpDirection::UP_DOWN_INCL);
    ctx.testArp.loadFixedNotes(TEST_ARP_NOTES, TEST_ARP_COUNT, 100);
    ctx.testArp.setPlaying(false, ctx.midi, micros());
    ctx.testView.outLastNote = -1;
    leds.syncStatus(ctx);
}

void handleEncShortClick(AppContext& ctx, LedController& leds) {
    switch (ctx.currentScreen) {
        case UiScreen::UI_GATE:        ctx.currentScreen = UiScreen::UI_BPM; break;
        case UiScreen::UI_BPM:         ctx.currentScreen = UiScreen::UI_RATE; break;
        case UiScreen::UI_RATE:        ctx.currentScreen = UiScreen::UI_SWING; break;
        case UiScreen::UI_SWING:
            ctx.currentScreen = (ctx.currentMode == DeviceMode::ARP)
                                    ? UiScreen::UI_ARP_DIR
                                    : UiScreen::UI_SEQ_LEN;
            break;
        case UiScreen::UI_ARP_DIR:     ctx.currentScreen = UiScreen::UI_MODE_SELECT; break;
        case UiScreen::UI_SEQ_LEN:     ctx.currentScreen = UiScreen::UI_MODE_SELECT; break;
        case UiScreen::UI_MODE_SELECT: ctx.currentScreen = UiScreen::UI_GATE; break;

        case UiScreen::UI_SYS_SELECT:
            if (ctx.sysSelectIsTest) {
                enterTestHwScreen(ctx);
            } else {
                ctx.currentScreen = UiScreen::UI_SET_MIDI_IN;
                leds.syncStatus(ctx);
            }
            break;

        case UiScreen::UI_SET_MIDI_IN:  ctx.currentScreen = UiScreen::UI_SET_MIDI_OUT; break;
        case UiScreen::UI_SET_MIDI_OUT: ctx.currentScreen = UiScreen::UI_SET_CLOCK; break;
        case UiScreen::UI_SET_CLOCK:    ctx.currentScreen = UiScreen::UI_SET_LAUNCH; break;
        case UiScreen::UI_SET_LAUNCH:   ctx.currentScreen = UiScreen::UI_SET_MIDI_IN; break;

        case UiScreen::UI_TEST_HW:       enterTestMidiInScreen(ctx, leds); break;
        case UiScreen::UI_TEST_MIDI_IN:  enterTestMidiOutScreen(ctx, leds); break;
        case UiScreen::UI_TEST_MIDI_OUT: enterTestHwScreen(ctx); break;
    }

    ctx.menuDetentAccum = 0;
    ctx.markUiDirty(UiAnim::SLIDE_LEFT);
}

void handleHwTestScreen(AppContext& ctx, int32_t detents) {
    digitalWrite(ACTIVE_LED_REC_HOLD, ctx.btnRec.isPressed() ? HIGH : LOW);
    digitalWrite(ACTIVE_LED_PLAY, ctx.btnPlay.isPressed() ? HIGH : LOW);

    if (detents != 0) {
        ctx.testView.encCounter += detents;
        snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain),
                 "ENC %+ld", static_cast<long>(ctx.testView.encCounter));
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub),
                 "%s", (detents > 0) ? "CLOCKWISE" : "COUNTER-CW");
        ctx.uiDirty = true;
    }

    if (ctx.btnRec.wasPressed()) {
        snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain), "REC");
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "LED_REC ON");
        ctx.uiDirty = true;
    } else if (ctx.btnRec.wasLongPressed()) {
        snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain), "REC");
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "LONG PRESS");
        ctx.uiDirty = true;
    } else if (ctx.btnRec.wasReleased()) {
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "CLICK:NEXT HOLD:EXIT");
        ctx.uiDirty = true;
    }

    if (ctx.btnPlay.wasPressed()) {
        snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain), "PLAY");
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "LED_PLAY ON");
        ctx.uiDirty = true;
    } else if (ctx.btnPlay.wasReleased()) {
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "CLICK:NEXT HOLD:EXIT");
        ctx.uiDirty = true;
    }

    if (ctx.btnRest.wasPressed()) {
        snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain), "REST/TIE");
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "PRESSED");
        ctx.uiDirty = true;
    } else if (ctx.btnRest.wasLongPressed()) {
        snprintf(ctx.testView.hwMain, sizeof(ctx.testView.hwMain), "REST/TIE");
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "TIE (LONG)");
        ctx.uiDirty = true;
    } else if (ctx.btnRest.wasReleased()) {
        snprintf(ctx.testView.hwSub, sizeof(ctx.testView.hwSub), "CLICK:NEXT HOLD:EXIT");
        ctx.uiDirty = true;
    }
}

void applyEncoderDelta(AppContext& ctx, LedController& leds, int32_t delta) {
    if (delta == 0) {
        return;
    }

    switch (ctx.currentScreen) {
        case UiScreen::UI_GATE: {
            const int32_t next = constrain(
                static_cast<int32_t>(ctx.gatePercent) + delta * GATE_STEP,
                static_cast<int32_t>(GATE_MIN), static_cast<int32_t>(GATE_MAX));
            if (next != ctx.gatePercent) {
                ctx.gatePercent = static_cast<uint8_t>(next);
                ctx.arp.setGatePercent(ctx.gatePercent);
                ctx.seq.setGatePercent(ctx.gatePercent);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_BPM: {
            if (ctx.settings.clockMode == ClockMode::EXT_MIDI) {
                break;
            }
            const int32_t next = constrain(
                static_cast<int32_t>(ctx.bpm) + delta,
                static_cast<int32_t>(BPM_MIN), static_cast<int32_t>(BPM_MAX));
            if (next != ctx.bpm) {
                ctx.bpm = static_cast<uint16_t>(next);
                ctx.arp.setBpm(ctx.bpm);
                ctx.seq.setBpm(ctx.bpm);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_RATE: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(ClockDivision::COUNT);
                int32_t next = (static_cast<int32_t>(ctx.clockDiv) + steps) % count;
                if (next < 0) next += count;
                ctx.clockDiv = static_cast<ClockDivision>(next);
                const uint8_t tps = divisionToTicks(ctx.clockDiv);
                ctx.arp.setTicksPerStep(tps);
                ctx.seq.setTicksPerStep(tps);
                ctx.seq.setFixedLength(seqLengthSteps(ctx.seqLengthMode, ctx.clockDiv));
                ctx.testArp.setTicksPerStep(tps);
                ctx.clock.extSwingPending = false;
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SWING: {
            const int32_t next = constrain(
                static_cast<int32_t>(ctx.swingPercent) + delta,
                static_cast<int32_t>(SWING_MIN), static_cast<int32_t>(SWING_MAX));
            if (next != ctx.swingPercent) {
                ctx.swingPercent = static_cast<uint8_t>(next);
                ctx.arp.setSwingPercent(ctx.swingPercent);
                ctx.seq.setSwingPercent(ctx.swingPercent);
                ctx.testArp.setSwingPercent(ctx.swingPercent);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_ARP_DIR: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(ArpDirection::COUNT);
                int32_t next = (static_cast<int32_t>(ctx.arpDirection) + steps) % count;
                if (next < 0) next += count;
                ctx.arpDirection = static_cast<ArpDirection>(next);
                ctx.arp.setDirection(ctx.arpDirection);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SEQ_LEN: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(SeqLengthMode::COUNT);
                int32_t next = (static_cast<int32_t>(ctx.seqLengthMode) + steps) % count;
                if (next < 0) next += count;
                ctx.seqLengthMode = static_cast<SeqLengthMode>(next);
                ctx.seq.setFixedLength(seqLengthSteps(ctx.seqLengthMode, ctx.clockDiv));
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_MODE_SELECT: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if ((steps & 1) != 0) {
                ctx.launchArmed = false;
                ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
                ctx.arp.allNotesOff(ctx.midi);
                ctx.seq.setRecording(false, ctx.midi);
                ctx.seq.setPlaying(false, ctx.midi, micros());
                ctx.currentMode = (ctx.currentMode == DeviceMode::ARP)
                                      ? DeviceMode::SEQ
                                      : DeviceMode::ARP;
                leds.syncStatus(ctx);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SYS_SELECT: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if ((steps & 1) != 0) {
                ctx.sysSelectIsTest = !ctx.sysSelectIsTest;
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SET_MIDI_IN: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                int32_t next = (static_cast<int32_t>(ctx.settings.midiInChannel) + steps) % 17;
                if (next < 0) next += 17;
                ctx.settings.midiInChannel = static_cast<uint8_t>(next);
                ctx.settingsStore.save(ctx.settings);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SET_MIDI_OUT: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                int32_t z = (static_cast<int32_t>(ctx.settings.midiOutChannel - 1) + steps) % 16;
                if (z < 0) z += 16;
                ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
                ctx.settings.midiOutChannel = static_cast<uint8_t>(z + 1);
                ctx.arp.setOutputChannel(ctx.settings.midiOutChannel, ctx.midi);
                ctx.seq.setOutputChannel(ctx.settings.midiOutChannel, ctx.midi);
                ctx.testArp.setOutputChannel(ctx.settings.midiOutChannel, ctx.midi);
                ctx.settingsStore.save(ctx.settings);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SET_CLOCK: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(ClockMode::COUNT);
                int32_t next = (static_cast<int32_t>(ctx.settings.clockMode) + steps) % count;
                if (next < 0) next += count;
                ctx.settings.clockMode     = static_cast<ClockMode>(next);
                ctx.clock                  = ClockState{};
                ctx.clock.nextMasterTickUs = micros();
                ctx.launchArmed            = false;
                ctx.settingsStore.save(ctx.settings);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_SET_LAUNCH: {
            const int32_t steps = consumeSlowMenuSteps(ctx, delta);
            if (steps != 0) {
                constexpr int32_t count = static_cast<int32_t>(LaunchQuantize::COUNT);
                int32_t next = (static_cast<int32_t>(ctx.settings.launchQuant) + steps) % count;
                if (next < 0) next += count;
                ctx.settings.launchQuant = static_cast<LaunchQuantize>(next);
                ctx.arp.setChordQuantizeMode(static_cast<uint8_t>(ctx.settings.launchQuant));
                ctx.settingsStore.save(ctx.settings);
                ctx.uiDirty = true;
            }
            break;
        }

        case UiScreen::UI_TEST_HW:
        case UiScreen::UI_TEST_MIDI_IN:
        case UiScreen::UI_TEST_MIDI_OUT:
            break;
    }
}

void startMasterClockOnBeatOne(AppContext& ctx, uint32_t nowUs) {
    if (ctx.settings.clockMode == ClockMode::INT_MASTER) {
        ctx.clock.masterTickCount  = 0;
        ctx.clock.intBarBeat       = 0;
        ctx.clock.extSwingPending  = false;
        ctx.clock.nextMasterTickUs = nowUs;
        ctx.midi.sendRealTime(0xFA);  // MIDI Start
    }
}

void handleSeqButtons(AppContext& ctx, LedController& leds,
                      uint32_t nowUs, bool extShouldArm) {
    // REC and PLAY are independent toggles so REC+PLAY loops while appending new notes
    if (ctx.btnRec.wasLongPressed()) {
        const bool wasPlaying = ctx.seq.isPlaying();
        ctx.launchArmed = false;
        ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
        ctx.seq.clear(ctx.midi);
        if (wasPlaying && ctx.settings.clockMode == ClockMode::INT_MASTER) {
            ctx.midi.sendRealTime(0xFC);
        }
        leds.syncStatus(ctx);
        ctx.uiDirty = true;
    } else if (ctx.btnRec.wasShortPressed()) {
        const bool wasPlaying = ctx.seq.isPlaying();
        ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
        ctx.seq.setRecording(!ctx.seq.isRecording(), ctx.midi);
        if (!ctx.seq.isRecording() && ctx.seq.length() == 0) {
            ctx.launchArmed = false;
        }
        if (wasPlaying && !ctx.seq.isPlaying() &&
            ctx.settings.clockMode == ClockMode::INT_MASTER) {
            ctx.midi.sendRealTime(0xFC);
        }
        leds.syncStatus(ctx);
        ctx.uiDirty = true;
    }

    if (ctx.btnPlay.wasPressed()) {
        if (ctx.seq.isPlaying()) {
            ctx.launchArmed = false;
            ctx.seq.setPlaying(false, ctx.midi, nowUs);
            if (ctx.settings.clockMode == ClockMode::INT_MASTER) {
                ctx.midi.sendRealTime(0xFC);
            }
        } else if (ctx.launchArmed) {
            ctx.launchArmed = false;
        } else if (ctx.seq.isRecording()) {
            // REC+PLAY waits for Beat 1 (start of bar) before launching the loop
            ctx.launchArmed = true;
        } else if (ctx.seq.length() > 0 && extShouldArm) {
            ctx.launchArmed = true;
        } else {
            ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
            ctx.seq.setPlaying(true, ctx.midi, nowUs, true);
            if (ctx.seq.isPlaying()) {
                startMasterClockOnBeatOne(ctx, nowUs);
            }
        }
        leds.syncStatus(ctx);
        ctx.uiDirty = true;
    }

    if (ctx.seq.isRecording()) {
        if (ctx.btnRest.wasLongPressed() && ctx.seq.toggleTieOnLastStep()) {
            ctx.uiDirty = true;
        } else if (ctx.btnRest.wasShortPressed() && ctx.seq.recordRest()) {
            ctx.uiDirty = true;
        }
    }
}

void handlePerformanceButtons(AppContext& ctx, LedController& leds, uint32_t nowUs) {
    const bool extShouldArm =
        (ctx.settings.clockMode == ClockMode::EXT_MIDI) &&
        (!ctx.clock.extClockActive || ctx.settings.launchQuant != LaunchQuantize::INSTANT);

    if (ctx.currentMode == DeviceMode::ARP) {
        if (ctx.btnRec.wasPressed()) {
            ctx.arp.setHold(!ctx.arp.isHoldEnabled(), ctx.midi);
            leds.syncStatus(ctx);
            ctx.uiDirty = true;
        }
        if (ctx.btnPlay.wasPressed()) {
            if (ctx.arp.isPlaying()) {
                ctx.launchArmed = false;
                ctx.arp.setPlaying(false, ctx.midi, nowUs);
                if (ctx.settings.clockMode == ClockMode::INT_MASTER) {
                    ctx.midi.sendRealTime(0xFC);
                }
            } else if (ctx.launchArmed) {
                ctx.launchArmed = false;
            } else if (extShouldArm) {
                ctx.launchArmed = true;
            } else {
                ctx.passThru.allNotesOff(ctx.settings.midiOutChannel, ctx.midi);
                ctx.arp.resetPattern();
                ctx.arp.setPlaying(true, ctx.midi, nowUs);
                startMasterClockOnBeatOne(ctx, nowUs);
            }
            leds.syncStatus(ctx);
            ctx.uiDirty = true;
        }
        return;
    }

    handleSeqButtons(ctx, leds, nowUs, extShouldArm);
}

}  // namespace

void updateControlsAndMenu(AppContext& ctx, LedController& leds,
                           uint32_t nowMs, uint32_t nowUs) {
    ctx.btnEnc.update(nowMs);
    ctx.btnRec.update(nowMs);
    ctx.btnPlay.update(nowMs);
    ctx.btnRest.update(nowMs);
    const int32_t detents = ctx.encoder.consumeDetents();

    if (ctx.btnEnc.wasLongPressed()) {
        if (isSystemScreen(ctx.currentScreen)) {
            exitSystemMenu(ctx, leds);
        } else {
            enterSystemMenu(ctx, leds);
        }
    } else if (ctx.btnEnc.wasShortPressed()) {
        ctx.lastUiActivityMs = nowMs;
        handleEncShortClick(ctx, leds);
    }

    if (ctx.currentScreen == UiScreen::UI_TEST_HW) {
        handleHwTestScreen(ctx, detents);
    } else if (ctx.currentScreen == UiScreen::UI_TEST_MIDI_OUT) {
        if (ctx.btnPlay.wasPressed()) {
            ctx.testArp.setPlaying(!ctx.testArp.isPlaying(), ctx.midi, nowUs);
            if (!ctx.testArp.isPlaying()) {
                ctx.testView.outLastNote = -1;
            }
            leds.syncStatus(ctx);
            ctx.uiDirty = true;
        }
    } else if (isSystemScreen(ctx.currentScreen)) {
        if (detents != 0) {
            applyEncoderDelta(ctx, leds, detents);
        }
    } else {
        handlePerformanceButtons(ctx, leds, nowUs);
        if (detents != 0) {
            ctx.lastUiActivityMs = nowMs;
            applyEncoderDelta(ctx, leds, detents);
        }
        if (ctx.currentScreen != UiScreen::UI_GATE &&
            (nowMs - ctx.lastUiActivityMs) >= UI_AUTORETURN_MS) {
            ctx.currentScreen   = UiScreen::UI_GATE;
            ctx.menuDetentAccum = 0;
            ctx.markUiDirty(UiAnim::SLIDE_RIGHT);
        }
    }
}
