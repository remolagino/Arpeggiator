#include "midi_router.h"
#include "clock_manager.h"

namespace {

void handleTestMidiInMonitor(AppContext& ctx, const MidiMessage& msg) {
    if (msg.type == MidiMessage::Type::CONTROL_CHANGE) {
        snprintf(ctx.testView.midiInMain, sizeof(ctx.testView.midiInMain), "CC #%u", msg.note);
        snprintf(ctx.testView.midiInSub, sizeof(ctx.testView.midiInSub),
                 "CH:%u VAL:%u", msg.channel, msg.vel);
    } else if (msg.type == MidiMessage::Type::PITCH_BEND) {
        const int16_t pb = static_cast<int16_t>((msg.vel << 7) | msg.note) - 8192;
        snprintf(ctx.testView.midiInMain, sizeof(ctx.testView.midiInMain), "PB %+d", pb);
        snprintf(ctx.testView.midiInSub, sizeof(ctx.testView.midiInSub),
                 "PITCH BEND CH:%u", msg.channel);
    } else {
        char noteBuf[8];
        MidiTransport::noteToName(msg.note, noteBuf, sizeof(noteBuf));
        snprintf(ctx.testView.midiInMain, sizeof(ctx.testView.midiInMain),
                 "%s (%u)", noteBuf, msg.note);
        snprintf(ctx.testView.midiInSub, sizeof(ctx.testView.midiInSub), "%s CH:%u V:%u",
                 (msg.type == MidiMessage::Type::NOTE_ON) ? "ON " : "OFF",
                 msg.channel, msg.vel);
    }
    ctx.uiDirty = true;
}

void routeArpNote(AppContext& ctx, const MidiMessage& msg, uint32_t nowUs) {
    const uint8_t prevCount  = ctx.arp.noteCount();
    const uint8_t prevQueued = ctx.arp.queuedNoteCount();
    const bool prevHasQueued = ctx.arp.hasQueuedChord();

    if (msg.type == MidiMessage::Type::NOTE_ON) {
        ctx.arp.handleNoteOn(msg.note, msg.vel, nowUs);
        if (!ctx.arp.isPlaying()) {
            ctx.passThru.noteOn(msg.note, msg.vel, ctx.settings.midiOutChannel, ctx.midi);
        }
    } else if (msg.type == MidiMessage::Type::NOTE_OFF) {
        ctx.arp.handleNoteOff(msg.note, ctx.midi);
        if (!ctx.arp.isPlaying()) {
            ctx.passThru.noteOff(msg.note, msg.vel, ctx.settings.midiOutChannel, ctx.midi);
        }
    }

    if (ctx.arp.noteCount() != prevCount || ctx.arp.queuedNoteCount() != prevQueued ||
        ctx.arp.hasQueuedChord() != prevHasQueued) {
        ctx.uiDirty = true;
    }
}

void routeSeqNote(AppContext& ctx, const MidiMessage& msg) {
    if (ctx.seq.isRecording()) {
        if (msg.type == MidiMessage::Type::NOTE_ON) {
            ctx.passThru.noteOn(msg.note, msg.vel, ctx.settings.midiOutChannel, ctx.midi);
            ctx.seq.recordNoteOn(msg.note, msg.vel);
        } else if (msg.type == MidiMessage::Type::NOTE_OFF) {
            ctx.passThru.noteOff(msg.note, msg.vel, ctx.settings.midiOutChannel, ctx.midi);
            if (ctx.seq.recordNoteOff(msg.note)) {
                ctx.uiDirty = true;
            }
        }
    } else if (ctx.seq.isPlaying()) {
        if (msg.type == MidiMessage::Type::NOTE_ON) {
            ctx.seq.transposeToNote(msg.note);
            ctx.uiDirty = true;
        }
    } else {
        if (msg.type == MidiMessage::Type::NOTE_ON) {
            ctx.passThru.noteOn(msg.note, msg.vel, ctx.settings.midiOutChannel, ctx.midi);
        } else if (msg.type == MidiMessage::Type::NOTE_OFF) {
            ctx.passThru.noteOff(msg.note, msg.vel, ctx.settings.midiOutChannel, ctx.midi);
        }
    }
}

}  // namespace

void pollAndRouteMidiInput(AppContext& ctx, LedController& leds, uint32_t nowUs) {
    MidiMessage msg;
    while (ctx.midi.poll(msg)) {
        if (msg.type == MidiMessage::Type::CLOCK) {
            handleExternalClockTick(ctx, leds, nowUs);
            continue;
        }
        if (msg.type == MidiMessage::Type::START ||
            msg.type == MidiMessage::Type::CONTINUE ||
            msg.type == MidiMessage::Type::STOP) {
            handleExternalTransport(ctx, leds, msg.type, nowUs);
            continue;
        }

        if (ctx.currentScreen == UiScreen::UI_TEST_MIDI_IN) {
            handleTestMidiInMonitor(ctx, msg);
            continue;
        }

        if (isSystemScreen(ctx.currentScreen)) {
            continue;
        }
        if (ctx.settings.midiInChannel != 0 && msg.channel != ctx.settings.midiInChannel) {
            continue;
        }

        if (msg.type == MidiMessage::Type::CONTROL_CHANGE) {
            ctx.midi.sendControlChange(msg.note, msg.vel, ctx.settings.midiOutChannel);
            continue;
        }
        if (msg.type == MidiMessage::Type::PITCH_BEND) {
            ctx.midi.sendPitchBend(msg.note, msg.vel, ctx.settings.midiOutChannel);
            continue;
        }

        if (ctx.currentMode == DeviceMode::ARP) {
            routeArpNote(ctx, msg, nowUs);
        } else {
            routeSeqNote(ctx, msg);
        }
    }
}
