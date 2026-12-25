"""Parser for Oxygen 8 / Midiman MidiSport raw USB-MIDI packets into standard MIDI messages.

The Midiman MidiSport / Keystation / Oxygen 8 V1 firmware (MidiSportKS.ihx) uses a
4-byte USB packet format [b0, b1, b2, b3] where:
  - b3 low nibble (b3 & 0x0F) = number of valid MIDI bytes in this packet (0..3)
  - b3 high nibble (b3 >> 4)  = MIDI cable/port number
  - b0..b[length-1]           = raw serial MIDI 1.0 byte stream (with Running Status)
"""

from __future__ import annotations

from typing import Iterable

_NOTE_NAMES = ("C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B")

# Expected total message length (including status byte) for Channel & System Common messages
_STATUS_LENGTH: dict[int, int] = {
    0x80: 3,  # Note Off
    0x90: 3,  # Note On
    0xA0: 3,  # Polyphonic Key Pressure
    0xB0: 3,  # Control Change
    0xC0: 2,  # Program Change
    0xD0: 2,  # Channel Pressure
    0xE0: 3,  # Pitch Bend
    0xF1: 2,  # MIDI Time Code Quarter Frame
    0xF2: 3,  # Song Position Pointer
    0xF3: 2,  # Song Select
    0xF6: 1,  # Tune Request
}


class Oxygen8Parser:
    """Stateful parser for Midiman 4-byte USB packets -> standard MIDI 1.0 messages."""

    def __init__(self) -> None:
        self._running_status: int | None = None
        self._current_msg: list[int] = []
        self._expected_len: int = 0
        self._in_sysex: bool = False
        self._sysex_buffer: list[int] = []

    def reset(self) -> None:
        """Reset parser state (e.g. after USB reconnect)."""
        self._running_status = None
        self._current_msg.clear()
        self._expected_len = 0
        self._in_sysex = False
        self._sysex_buffer.clear()

    def parse_packet(self, raw_data: bytes | bytearray | Iterable[int]) -> list[list[int]]:
        """Decode a Midiman USB transfer buffer into zero or more complete MIDI messages."""
        data = bytes(raw_data)
        messages: list[list[int]] = []

        packet_count = len(data) // 4
        for idx in range(packet_count):
            offset = idx * 4
            b0, b1, b2, b3 = data[offset : offset + 4]
            length = b3 & 0x0F
            if length == 0 or length > 3:
                continue

            for byte in (b0, b1, b2)[:length]:
                msg = self._feed_midi_byte(byte)
                if msg is not None:
                    messages.append(msg)

        return messages

    def _feed_midi_byte(self, byte: int) -> list[int] | None:
        """Feed one raw MIDI 1.0 byte into the state machine."""
        # System Real-Time messages (0xF8..0xFF): 1 byte, can interleave anywhere
        if byte >= 0xF8:
            return [byte]

        # SysEx end (0xF7)
        if byte == 0xF7:
            if self._in_sysex:
                self._sysex_buffer.append(0xF7)
                complete = list(self._sysex_buffer)
                self._sysex_buffer.clear()
                self._in_sysex = False
                return complete
            return None

        # Any other status byte (0x80..0xF6)
        if byte >= 0x80:
            self._in_sysex = False
            self._sysex_buffer.clear()
            self._current_msg.clear()
            self._expected_len = 0

            if byte == 0xF0:
                self._running_status = None
                self._in_sysex = True
                self._sysex_buffer = [0xF0]
                return None

            if byte >= 0xF0:
                # System Common clears running status
                self._running_status = None
                expected = _STATUS_LENGTH.get(byte, 0)
                if expected == 1:
                    return [byte]
                if expected > 1:
                    self._current_msg = [byte]
                    self._expected_len = expected
                return None

            # Channel Voice status byte (0x80..0xEF)
            self._running_status = byte
            self._expected_len = _STATUS_LENGTH[byte & 0xF0]
            self._current_msg = [byte]
            return None

        # Data byte (0x00..0x7F)
        if self._in_sysex:
            self._sysex_buffer.append(byte)
            return None

        if not self._current_msg:
            if self._running_status is None:
                return None
            self._current_msg = [self._running_status]
            self._expected_len = _STATUS_LENGTH[self._running_status & 0xF0]

        self._current_msg.append(byte)
        if len(self._current_msg) >= self._expected_len:
            complete = list(self._current_msg)
            self._current_msg.clear()
            self._expected_len = 0
            return complete

        return None


def _note_name(note: int) -> str:
    """Convert MIDI note number (0-127) to human-readable name (e.g. C4)."""
    octave = (note // 12) - 1
    return f"{_NOTE_NAMES[note % 12]}{octave}"


def format_midi_message(msg: list[int]) -> str:
    """Return a concise, human-readable description of a MIDI message for logging."""
    if not msg:
        return "EMPTY"

    status = msg[0]
    hex_str = " ".join(f"{b:02X}" for b in msg)

    if status == 0xF0:
        return f"SysEx ({len(msg)} bytes) [{hex_str}]"
    if status == 0xFE:
        return f"Active Sensing [{hex_str}]"
    if status == 0xF8:
        return f"MIDI Clock [{hex_str}]"
    if status >= 0xF0:
        return f"System 0x{status:02X} [{hex_str}]"

    msg_type = status & 0xF0
    channel = (status & 0x0F) + 1

    if msg_type == 0x90 and len(msg) >= 3:
        if msg[2] == 0:
            return f"Ch{channel:02d} Note Off {_note_name(msg[1])} ({msg[1]}) [{hex_str}]"
        return f"Ch{channel:02d} Note On  {_note_name(msg[1])} ({msg[1]}) vel={msg[2]} [{hex_str}]"
    if msg_type == 0x80 and len(msg) >= 3:
        return f"Ch{channel:02d} Note Off {_note_name(msg[1])} ({msg[1]}) vel={msg[2]} [{hex_str}]"
    if msg_type == 0xB0 and len(msg) >= 3:
        cc_label = {1: "ModWheel", 64: "Sustain"}.get(msg[1], f"CC{msg[1]}")
        return f"Ch{channel:02d} {cc_label} val={msg[2]} [{hex_str}]"
    if msg_type == 0xC0 and len(msg) >= 2:
        return f"Ch{channel:02d} Program Change {msg[1]} [{hex_str}]"
    if msg_type == 0xE0 and len(msg) >= 3:
        bend = ((msg[2] << 7) | msg[1]) - 8192
        return f"Ch{channel:02d} Pitch Bend {bend:+d} [{hex_str}]"
    if msg_type == 0xD0 and len(msg) >= 2:
        return f"Ch{channel:02d} Channel Pressure {msg[1]} [{hex_str}]"
    if msg_type == 0xA0 and len(msg) >= 3:
        return f"Ch{channel:02d} Poly Pressure {_note_name(msg[1])} val={msg[2]} [{hex_str}]"

    return f"MIDI [{hex_str}]"
