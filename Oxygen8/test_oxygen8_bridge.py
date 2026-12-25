"""Unit tests for the Oxygen 8 USB-to-MIDI bridge modules."""

from __future__ import annotations

import tempfile
import unittest
from pathlib import Path
from unittest.mock import MagicMock

from ezusb_loader import EZUSB_CPUCS_ADDR, parse_ihx_file, upload_firmware
from oxygen8_parser import Oxygen8Parser, format_midi_message


class TestEzUsbLoader(unittest.TestCase):
    def test_parse_valid_ihx(self) -> None:
        # :02 0000 00 1234 B8 -> sum = 02+00+00+00+12+34 = 0x48 -> (-0x48)&0xFF = 0xB8
        ihx_content = "# Comment header\n; Semicolon comment\n:020000001234B8\n:00000001FF\n"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "test.ihx"
            path.write_text(ihx_content, encoding="ascii")
            records = parse_ihx_file(path)

        self.assertEqual(len(records), 1)
        self.assertEqual(records[0].address, 0x0000)
        self.assertEqual(records[0].data, bytes([0x12, 0x34]))

    def test_parse_bad_checksum_raises(self) -> None:
        ihx_content = ":02000000123400\n:00000001FF\n"
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "bad.ihx"
            path.write_text(ihx_content, encoding="ascii")
            with self.assertRaises(ValueError):
                parse_ihx_file(path)

    def test_upload_firmware_sequence(self) -> None:
        ihx_content = ":02010000AABB98\n:00000001FF\n"
        mock_dev = MagicMock()
        mock_dev.ctrl_transfer.side_effect = lambda rt, req, val, idx, data, timeout: len(data)

        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "fw.ihx"
            path.write_text(ihx_content, encoding="ascii")
            total = upload_firmware(mock_dev, path)

        self.assertEqual(total, 2)
        calls = mock_dev.ctrl_transfer.call_args_list
        self.assertEqual(len(calls), 3)
        self.assertEqual(calls[0].args[2], EZUSB_CPUCS_ADDR)
        self.assertEqual(calls[0].args[4], b"\x01")
        self.assertEqual(calls[1].args[2], 0x0100)
        self.assertEqual(calls[1].args[4], b"\xaa\xbb")
        self.assertEqual(calls[2].args[2], EZUSB_CPUCS_ADDR)
        self.assertEqual(calls[2].args[4], b"\x00")


class TestOxygen8Parser(unittest.TestCase):
    def setUp(self) -> None:
        self.parser = Oxygen8Parser()

    def test_midiman_note_on_off_cc_pitchbend_pc(self) -> None:
        # Midiman 4-byte format: [b0, b1, b2, (port<<4)|len]
        raw = bytes(
            [
                0x90, 0x3C, 0x64, 0x03,  # Note On C4 vel 100 (3 bytes)
                0x80, 0x3C, 0x00, 0x03,  # Note Off C4 (3 bytes)
                0xB0, 0x01, 0x7F, 0x03,  # Mod Wheel (CC1) = 127
                0xE0, 0x00, 0x40, 0x03,  # Pitch Bend center
                0xC0, 0x05, 0x00, 0x02,  # Program Change 5 (2 bytes)
                0xFE, 0x00, 0x00, 0x01,  # Active Sensing (1 byte)
                0x00, 0x00, 0x00, 0x00,  # Empty padding (0 bytes)
            ]
        )
        msgs = self.parser.parse_packet(raw)
        self.assertEqual(
            msgs,
            [
                [0x90, 0x3C, 0x64],
                [0x80, 0x3C, 0x00],
                [0xB0, 0x01, 0x7F],
                [0xE0, 0x00, 0x40],
                [0xC0, 0x05],
                [0xFE],
            ],
        )

    def test_running_status_and_split_packets(self) -> None:
        # Note On split across 1-byte/2-byte packets + Running Status Note Off (vel=0)
        raw = bytes(
            [
                0x90, 0x00, 0x00, 0x01,  # Status 0x90
                0x3C, 0x64, 0x00, 0x02,  # Data: C4, vel 100
                0x3C, 0x00, 0x00, 0x02,  # Running status: C4, vel 0
            ]
        )
        msgs = self.parser.parse_packet(raw)
        self.assertEqual(msgs, [[0x90, 0x3C, 0x64], [0x90, 0x3C, 0x00]])

    def test_sysex_reassembly(self) -> None:
        raw = bytes(
            [
                0xF0, 0x7E, 0x7F, 0x03,
                0x06, 0xF7, 0x00, 0x02,
            ]
        )
        msgs = self.parser.parse_packet(raw)
        self.assertEqual(msgs, [[0xF0, 0x7E, 0x7F, 0x06, 0xF7]])

    def test_format_midi_message(self) -> None:
        self.assertIn("Note On", format_midi_message([0x90, 0x3C, 0x64]))
        self.assertIn("C4", format_midi_message([0x90, 0x3C, 0x64]))
        self.assertIn("ModWheel", format_midi_message([0xB0, 0x01, 0x40]))
        self.assertIn("Sustain", format_midi_message([0xB0, 0x40, 0x7F]))
        self.assertIn("Pitch Bend +0", format_midi_message([0xE0, 0x00, 0x40]))
        self.assertIn("Active Sensing", format_midi_message([0xFE]))


if __name__ == "__main__":
    unittest.main()
