"""Virtual MIDI output wrapper using python-rtmidi (loopMIDI compatible)."""

from __future__ import annotations

import logging

import rtmidi

LOGGER = logging.getLogger(__name__)


def list_midi_output_ports() -> list[str]:
    """Return the list of all available MIDI output port names."""
    midi_out = rtmidi.MidiOut()
    try:
        return list(midi_out.get_ports())
    finally:
        del midi_out


def _find_matching_port_index(ports: list[str], target_name: str) -> int | None:
    """Find an exact or case-insensitive substring match for target_name."""
    target_lower = target_name.lower()
    for idx, name in enumerate(ports):
        if name.lower() == target_lower:
            return idx
    for idx, name in enumerate(ports):
        if target_lower in name.lower():
            return idx
    return None


class MidiOutput:
    """Manages a single python-rtmidi output port connection."""

    def __init__(self, target_port_name: str) -> None:
        self._target_port_name = target_port_name
        self._midi_out: rtmidi.MidiOut | None = None
        self._opened_port_name: str | None = None

    @property
    def is_open(self) -> bool:
        return self._midi_out is not None and self._opened_port_name is not None

    @property
    def opened_port_name(self) -> str | None:
        return self._opened_port_name

    def open(self) -> str:
        """Open the target MIDI output port or raise RuntimeError if not found."""
        midi_out = rtmidi.MidiOut()
        ports = list(midi_out.get_ports())
        idx = _find_matching_port_index(ports, self._target_port_name)
        if idx is None:
            del midi_out
            available = ", ".join(f'"{p}"' for p in ports) if ports else "(none)"
            raise RuntimeError(
                f'MIDI output port matching "{self._target_port_name}" not found. '
                f"Available ports: {available}. "
                "Make sure loopMIDI is running with that port created."
            )

        midi_out.open_port(idx)
        self._midi_out = midi_out
        self._opened_port_name = ports[idx]
        LOGGER.info('Opened MIDI output port: "%s"', self._opened_port_name)
        return self._opened_port_name

    def send(self, message: list[int]) -> None:
        """Forward a standard MIDI message to the opened virtual port."""
        if self._midi_out is None:
            raise RuntimeError("Cannot send MIDI message: output port is not open.")
        self._midi_out.send_message(message)

    def close(self) -> None:
        """Close the MIDI output port cleanly."""
        if self._midi_out is not None:
            try:
                self._midi_out.close_port()
            finally:
                self._midi_out = None
                self._opened_port_name = None
