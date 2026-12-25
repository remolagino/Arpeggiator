"""Main entry point for the Oxygen 8 (V1) User-Space USB-to-MIDI Bridge."""

from __future__ import annotations

import logging
import sys
import time
from typing import Any

import usb.core
import usb.util

from config import BridgeConfig, load_config
from ezusb_loader import upload_firmware
from midi_output import MidiOutput, list_midi_output_ports
from oxygen8_parser import Oxygen8Parser, format_midi_message
from usb_device import (
    UsbMidiConnection,
    find_usb_device,
    get_libusb_backend,
    open_midi_connection,
    wait_for_reenumeration,
)

LOGGER = logging.getLogger("oxygen8.bridge")


def _configure_logging(debug: bool) -> None:
    level = logging.DEBUG if debug else logging.INFO
    logging.basicConfig(
        level=level,
        format="%(asctime)s [%(levelname)s] %(message)s",
        datefmt="%H:%M:%S",
    )


def _print_midi_ports() -> int:
    ports = list_midi_output_ports()
    if not ports:
        print("No MIDI output ports found.")
        return 0
    print("Available MIDI output ports:")
    for idx, name in enumerate(ports):
        print(f"  [{idx}] {name}")
    return 0


def _ensure_operational_device(cfg: BridgeConfig, backend: Any) -> Any | None:
    """Return an operational Oxygen 8 USB device, uploading firmware if in bootloader mode."""
    op_dev = find_usb_device(cfg.vid, cfg.pid_operational, backend)
    if op_dev is not None:
        LOGGER.info(
            "Detected Oxygen 8 in operational MIDI mode (VID=0x%04X PID=0x%04X).",
            cfg.vid,
            cfg.pid_operational,
        )
        return op_dev

    boot_dev = find_usb_device(cfg.vid, cfg.pid_bootloader, backend)
    if boot_dev is None:
        return None

    LOGGER.info(
        "Detected Oxygen 8 in bootloader mode (VID=0x%04X PID=0x%04X).",
        cfg.vid,
        cfg.pid_bootloader,
    )
    try:
        upload_firmware(boot_dev, cfg.firmware_path)
    finally:
        usb.util.dispose_resources(boot_dev)

    LOGGER.info(
        "Waiting up to %.1fs for re-enumeration under PID=0x%04X...",
        cfg.reenum_timeout_sec,
        cfg.pid_operational,
    )
    op_dev = wait_for_reenumeration(
        vid=cfg.vid,
        pid_operational=cfg.pid_operational,
        backend=backend,
        timeout_sec=cfg.reenum_timeout_sec,
    )
    if op_dev is None:
        LOGGER.warning(
            "Device did not re-enumerate under PID=0x%04X within %.1fs. "
            "Verify WinUSB is installed for PID 0x%04X in Zadig.",
            cfg.pid_operational,
            cfg.reenum_timeout_sec,
            cfg.pid_operational,
        )
    return op_dev


def _stream_midi_loop(
    conn: UsbMidiConnection,
    midi_out: MidiOutput,
    parser: Oxygen8Parser,
    cfg: BridgeConfig,
) -> None:
    """Continuously read USB packets and forward decoded MIDI messages until disconnect."""
    parser.reset()
    LOGGER.info("Streaming MIDI -> \"%s\" (Ctrl+C to stop).", midi_out.opened_port_name)
    while True:
        raw = conn.read_packet(cfg.usb_read_timeout_ms)
        if not raw:
            continue

        if cfg.debug_usb:
            LOGGER.info("USB RX (%dB): %s", len(raw), raw.hex(" ").upper())

        for msg in parser.parse_packet(raw):
            midi_out.send(msg)
            if cfg.debug_midi:
                LOGGER.info("MIDI TX: %s", format_midi_message(msg))


def run_bridge(cfg: BridgeConfig) -> int:
    """Run the hot-plug resilient Oxygen 8 USB-to-MIDI bridge loop."""
    backend = get_libusb_backend()
    midi_out = MidiOutput(cfg.midi_port)
    parser = Oxygen8Parser()

    try:
        midi_out.open()
    except RuntimeError as exc:
        LOGGER.error("%s", exc)
        return 1

    waiting_logged = False
    try:
        while True:
            try:
                op_dev = _ensure_operational_device(cfg, backend)
                if op_dev is None:
                    if not waiting_logged:
                        LOGGER.info(
                            "Waiting for Oxygen 8 (VID=0x%04X, boot PID=0x%04X, MIDI PID=0x%04X)...",
                            cfg.vid,
                            cfg.pid_bootloader,
                            cfg.pid_operational,
                        )
                        waiting_logged = True
                    time.sleep(cfg.poll_interval_sec)
                    continue

                waiting_logged = False
                conn = open_midi_connection(op_dev)
                try:
                    _stream_midi_loop(conn, midi_out, parser, cfg)
                finally:
                    conn.close()

            except (usb.core.USBError, OSError) as exc:
                LOGGER.warning("USB connection lost (%s). Waiting for reconnect...", exc)
                waiting_logged = False
                time.sleep(cfg.poll_interval_sec)
            except FileNotFoundError as exc:
                LOGGER.error("%s", exc)
                time.sleep(max(cfg.poll_interval_sec, 3.0))
    except KeyboardInterrupt:
        LOGGER.info("Shutting down Oxygen 8 bridge.")
        return 0
    finally:
        midi_out.close()


def main(argv: list[str] | None = None) -> int:
    """CLI entry point."""
    cfg = load_config(argv)
    _configure_logging(debug=cfg.debug_usb)

    if cfg.list_ports:
        return _print_midi_ports()

    return run_bridge(cfg)


if __name__ == "__main__":
    sys.exit(main())
