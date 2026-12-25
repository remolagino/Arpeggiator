#include "ui_presenter.h"

namespace {

void fillStatusLeft(const AppContext& ctx, UiSnapshot& snap) {
    switch (ctx.currentScreen) {
        case UiScreen::UI_SYS_SELECT:
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SYSTEM");
            return;
        case UiScreen::UI_SET_MIDI_IN:
        case UiScreen::UI_SET_MIDI_OUT:
        case UiScreen::UI_SET_CLOCK:
        case UiScreen::UI_SET_LAUNCH:
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SETTINGS");
            return;
        case UiScreen::UI_TEST_HW:
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "TEST HW");
            return;
        case UiScreen::UI_TEST_MIDI_IN:
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "TEST IN");
            return;
        case UiScreen::UI_TEST_MIDI_OUT:
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "TEST OUT");
            return;
        default:
            break;
    }

    if (ctx.currentMode == DeviceMode::ARP) {
        if (ctx.arp.hasQueuedChord()) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "ARP HLD>%u",
                     ctx.arp.queuedNoteCount());
            return;
        }
        const uint8_t n = ctx.arp.noteCount();
        const char* st  = ctx.launchArmed
                              ? "ARM"
                              : (ctx.arp.isHoldEnabled()
                                     ? (ctx.arp.isPlaying() ? "HOLD" : "H-SP")
                                     : (ctx.arp.isPlaying() ? "PLAY" : "STOP"));
        if (n > 0) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "ARP %s %u", st, n);
        } else {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "ARP %s", st);
        }
        return;
    }

    const uint8_t fixedLen = ctx.seq.fixedLength();
    const uint8_t loopLen  = ctx.seq.loopLength();
    const uint8_t recShown = (fixedLen > 0 && ctx.seq.length() > fixedLen)
                                 ? fixedLen
                                 : ctx.seq.length();
    const char* tieFlag    = ctx.seq.lastRecordedStepIsTied() ? "T" : "";

    if (ctx.launchArmed) {
        if (ctx.seq.isRecording() && fixedLen > 0) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "REC ARM %02u/%02u",
                     recShown, fixedLen);
        } else {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "%s ARM %02u",
                     ctx.seq.isRecording() ? "REC" : "SEQ", loopLen);
        }
    } else if (ctx.seq.isRecording() && ctx.seq.isPlaying()) {
        if (ctx.seq.length() == 0) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "REC+P 00/%02u", loopLen);
        } else {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "REC+P %02u/%02u%s",
                     ctx.seq.displayedStep() + 1, loopLen, tieFlag);
        }
    } else if (ctx.seq.isRecording()) {
        if (fixedLen > 0) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "REC %02u/%02u%s",
                     recShown, fixedLen, tieFlag);
        } else {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ REC %02u%s",
                     ctx.seq.length(), tieFlag);
        }
    } else if (ctx.seq.isPlaying()) {
        const int8_t tr = ctx.seq.transposeSemitones();
        if (tr != 0) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ %02u/%02u %+d",
                     ctx.seq.displayedStep() + 1, loopLen, tr);
        } else {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ %02u/%02u",
                     ctx.seq.displayedStep() + 1, loopLen);
        }
    } else if (ctx.seq.length() == 0) {
        if (fixedLen > 0) {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ 00/%02u", fixedLen);
        } else {
            snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ EMPTY");
        }
    } else if (fixedLen > 0) {
        snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ %02u/%02u",
                 recShown, fixedLen);
    } else {
        snprintf(snap.statusLeft, sizeof(snap.statusLeft), "SEQ 00/%02u", ctx.seq.length());
    }
}

void fillStatusRight(const AppContext& ctx, UiSnapshot& snap) {
    if (ctx.settings.clockMode == ClockMode::EXT_MIDI) {
        if (ctx.clock.extClockActive && ctx.clock.extMeasuredBpm > 0) {
            snprintf(snap.statusRight, sizeof(snap.statusRight), "EXT %u",
                     ctx.clock.extMeasuredBpm);
        } else {
            snprintf(snap.statusRight, sizeof(snap.statusRight), "EXT ---");
        }
    } else if (ctx.settings.clockMode == ClockMode::INT_MASTER) {
        snprintf(snap.statusRight, sizeof(snap.statusRight), "MST %u", ctx.bpm);
    } else {
        snprintf(snap.statusRight, sizeof(snap.statusRight), "%u BPM", ctx.bpm);
    }
}

}  // namespace

void buildUiSnapshot(const AppContext& ctx, UiSnapshot& snap) {
    snap = UiSnapshot{};
    fillStatusLeft(ctx, snap);
    fillStatusRight(ctx, snap);

    switch (ctx.currentScreen) {
        case UiScreen::UI_GATE:
            if (ctx.gatePercent >= 100) {
                snprintf(snap.main, sizeof(snap.main), "LEGATO");
            } else {
                snprintf(snap.main, sizeof(snap.main), "%u%%", ctx.gatePercent);
            }
            snap.mainSize = 3;
            snap.gateBar  = ctx.gatePercent;
            break;

        case UiScreen::UI_BPM:
            if (ctx.settings.clockMode == ClockMode::EXT_MIDI) {
                snprintf(snap.title, sizeof(snap.title), "EXT MIDI CLOCK");
                if (ctx.clock.extClockActive && ctx.clock.extMeasuredBpm > 0) {
                    snprintf(snap.main, sizeof(snap.main), "%u", ctx.clock.extMeasuredBpm);
                    snprintf(snap.sub, sizeof(snap.sub), "LOCKED TO MASTER");
                } else {
                    snprintf(snap.main, sizeof(snap.main), "WAIT...");
                    snprintf(snap.sub, sizeof(snap.sub), "NO CLOCK SIGNAL");
                }
                snap.mainSize = 2;
            } else {
                snprintf(snap.title, sizeof(snap.title), "TEMPO (BPM)");
                snprintf(snap.main, sizeof(snap.main), "%u", ctx.bpm);
                snap.mainSize = 3;
            }
            break;

        case UiScreen::UI_RATE:
            snprintf(snap.title, sizeof(snap.title), "RATE / DIV");
            snprintf(snap.main, sizeof(snap.main), "%s", divisionToString(ctx.clockDiv));
            snap.mainSize = 3;
            break;

        case UiScreen::UI_SWING: {
            snprintf(snap.title, sizeof(snap.title), "SWING");
            snprintf(snap.main, sizeof(snap.main), "%u%%", ctx.swingPercent);
            const char* feel = (ctx.swingPercent == 50)
                                   ? "STRAIGHT"
                                   : ((ctx.swingPercent == 66 || ctx.swingPercent == 67)
                                          ? "TRIPLET"
                                          : "GROOVE");
            snprintf(snap.sub, sizeof(snap.sub), "%s", feel);
            snap.mainSize = 2;
            break;
        }

        case UiScreen::UI_ARP_DIR: {
            snprintf(snap.title, sizeof(snap.title), "ARP DIRECTION");
            snprintf(snap.main, sizeof(snap.main), "%s", arpDirMainLabel(ctx.arpDirection));
            const char* sub = arpDirSubLabel(ctx.arpDirection);
            if (sub != nullptr) {
                snprintf(snap.sub, sizeof(snap.sub), "%s", sub);
                snap.mainSize = 2;
            } else {
                snap.mainSize = 3;
            }
            break;
        }

        case UiScreen::UI_SEQ_LEN: {
            snprintf(snap.title, sizeof(snap.title), "SEQ LENGTH");
            const uint8_t eff = seqLengthSteps(ctx.seqLengthMode, ctx.clockDiv);
            if (eff == 0) {
                snprintf(snap.main, sizeof(snap.main), "LOOP");
            } else {
                snprintf(snap.main, sizeof(snap.main), "%u", eff);
            }
            formatSeqLengthSub(ctx.seqLengthMode, ctx.clockDiv, snap.sub, sizeof(snap.sub));
            snap.mainSize = 2;
            break;
        }

        case UiScreen::UI_MODE_SELECT:
            snprintf(snap.title, sizeof(snap.title), "MODE");
            snprintf(snap.main, sizeof(snap.main), "%s",
                     (ctx.currentMode == DeviceMode::ARP) ? "ARP" : "SEQ");
            snap.mainSize = 3;
            break;

        case UiScreen::UI_SYS_SELECT:
            snprintf(snap.title, sizeof(snap.title), "SELECT MENU");
            snprintf(snap.main, sizeof(snap.main), "%s",
                     ctx.sysSelectIsTest ? "TEST" : "SETTINGS");
            snprintf(snap.sub, sizeof(snap.sub), "CLICK:OK  HOLD:EXIT");
            snap.mainSize = 2;
            break;

        case UiScreen::UI_SET_MIDI_IN:
            snprintf(snap.title, sizeof(snap.title), "MIDI IN CHANNEL");
            if (ctx.settings.midiInChannel == 0) {
                snprintf(snap.main, sizeof(snap.main), "ALL");
            } else {
                snprintf(snap.main, sizeof(snap.main), "CH %u", ctx.settings.midiInChannel);
            }
            snprintf(snap.sub, sizeof(snap.sub), "CLICK:NEXT HOLD:EXIT");
            snap.mainSize = 2;
            break;

        case UiScreen::UI_SET_MIDI_OUT:
            snprintf(snap.title, sizeof(snap.title), "MIDI OUT CHANNEL");
            snprintf(snap.main, sizeof(snap.main), "CH %u", ctx.settings.midiOutChannel);
            snprintf(snap.sub, sizeof(snap.sub), "CLICK:NEXT HOLD:EXIT");
            snap.mainSize = 2;
            break;

        case UiScreen::UI_SET_CLOCK:
            snprintf(snap.title, sizeof(snap.title), "CLOCK SOURCE");
            snprintf(snap.main, sizeof(snap.main), "%s",
                     clockModeToString(ctx.settings.clockMode));
            snprintf(snap.sub, sizeof(snap.sub), "CLICK:NEXT HOLD:EXIT");
            snap.mainSize = 2;
            break;

        case UiScreen::UI_SET_LAUNCH:
            snprintf(snap.title, sizeof(snap.title), "SYNC LAUNCH");
            snprintf(snap.main, sizeof(snap.main), "%s",
                     launchQuantizeToString(ctx.settings.launchQuant));
            snprintf(snap.sub, sizeof(snap.sub), "CLICK:NEXT HOLD:EXIT");
            snap.mainSize = 2;
            break;

        case UiScreen::UI_TEST_HW:
            snprintf(snap.title, sizeof(snap.title), "BUTTONS & ENC");
            snprintf(snap.main, sizeof(snap.main), "%s", ctx.testView.hwMain);
            snprintf(snap.sub, sizeof(snap.sub), "%s", ctx.testView.hwSub);
            snap.mainSize = 2;
            break;

        case UiScreen::UI_TEST_MIDI_IN:
            snprintf(snap.title, sizeof(snap.title), "MIDI IN MONITOR");
            snprintf(snap.main, sizeof(snap.main), "%s", ctx.testView.midiInMain);
            snprintf(snap.sub, sizeof(snap.sub), "%s", ctx.testView.midiInSub);
            snap.mainSize = 2;
            break;

        case UiScreen::UI_TEST_MIDI_OUT:
            snprintf(snap.title, sizeof(snap.title), "ARP OUT (PLAY BTN)");
            if (ctx.testArp.isPlaying()) {
                if (ctx.testView.outLastNote >= 0) {
                    MidiTransport::noteToName(static_cast<uint8_t>(ctx.testView.outLastNote),
                                              snap.main, sizeof(snap.main));
                } else {
                    snprintf(snap.main, sizeof(snap.main), "PLAY");
                }
                snprintf(snap.sub, sizeof(snap.sub), "PLAYING ON CH %u",
                         ctx.settings.midiOutChannel);
            } else {
                snprintf(snap.main, sizeof(snap.main), "STOPPED");
                snprintf(snap.sub, sizeof(snap.sub), "CH %u  PRESS PLAY",
                         ctx.settings.midiOutChannel);
            }
            snap.mainSize = 2;
            break;
    }
}

void pushUiSnapshot(AppContext& ctx) {
    UiSnapshot snap;
    buildUiSnapshot(ctx, snap);
    ctx.oled.push(snap, ctx.pendingAnim);
    ctx.uiDirty     = false;
    ctx.pendingAnim = UiAnim::NONE;
}
