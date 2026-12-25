"""Configuration and CLI argument parsing for the Oxygen 8 USB-to-MIDI bridge."""

from __future__ import annotations

import argparse
import json
from dataclasses import dataclass
from pathlib import Path
from typing import Any

DEFAULT_VID = 0x0763
DEFAULT_PID_BOOTLOADER = 0x1014
DEFAULT_PID_OPERATIONAL = 0x1015
DEFAULT_MIDI_PORT = "Oxygen8 Bridge"
DEFAULT_FIRMWARE_DIR = "firmware"
DEFAULT_CONFIG_PATH = "config.json"


@dataclass(frozen=True)
class BridgeConfig:
    """Runtime configuration for the Oxygen 8 bridge."""

    vid: int = DEFAULT_VID
    pid_bootloader: int = DEFAULT_PID_BOOTLOADER
    pid_operational: int = DEFAULT_PID_OPERATIONAL
    midi_port: str = DEFAULT_MIDI_PORT
    firmware_path: Path = Path(DEFAULT_FIRMWARE_DIR)
    poll_interval_sec: float = 1.0
    reenum_timeout_sec: float = 10.0
    usb_read_timeout_ms: int = 250
    debug_midi: bool = False
    debug_usb: bool = False
    list_ports: bool = False


def _parse_int(value: Any, default: int) -> int:
    """Parse an int or hex string (e.g. '0x0763') with a fallback default."""
    if value is None:
        return default
    if isinstance(value, int):
        return value
    if isinstance(value, str):
        return int(value, 0)
    raise ValueError(f"Expected integer or hex string, got {type(value).__name__}")


def load_json_config(path: Path) -> dict[str, Any]:
    """Load optional JSON configuration file if it exists."""
    if not path.is_file():
        return {}
    with path.open("r", encoding="utf-8") as handle:
        data = json.load(handle)
    if not isinstance(data, dict):
        raise ValueError(f"Config file {path} must contain a JSON object")
    return data


def build_arg_parser() -> argparse.ArgumentParser:
    """Construct the CLI argument parser."""
    parser = argparse.ArgumentParser(
        description="Oxygen 8 (V1) User-Space USB-to-MIDI Bridge for Windows 11",
    )
    parser.add_argument(
        "--config",
        type=Path,
        default=Path(DEFAULT_CONFIG_PATH),
        help="Path to JSON config file (default: config.json)",
    )
    parser.add_argument(
        "--port",
        type=str,
        default=None,
        help=f'Target virtual MIDI output port name (default: "{DEFAULT_MIDI_PORT}")',
    )
    parser.add_argument(
        "--firmware",
        type=Path,
        default=None,
        help=f'Path to .ihx firmware file or directory (default: "{DEFAULT_FIRMWARE_DIR}")',
    )
    parser.add_argument(
        "--vid",
        type=lambda s: int(s, 0),
        default=None,
        help=f"USB Vendor ID in hex or decimal (default: 0x{DEFAULT_VID:04X})",
    )
    parser.add_argument(
        "--pid-boot",
        type=lambda s: int(s, 0),
        default=None,
        help=f"Pre-firmware bootloader PID (default: 0x{DEFAULT_PID_BOOTLOADER:04X})",
    )
    parser.add_argument(
        "--pid-midi",
        type=lambda s: int(s, 0),
        default=None,
        help=f"Post-firmware operational PID (default: 0x{DEFAULT_PID_OPERATIONAL:04X})",
    )
    parser.add_argument(
        "--debug-midi",
        action="store_true",
        help="Print decoded MIDI events in real time",
    )
    parser.add_argument(
        "--debug-usb",
        action="store_true",
        help="Print raw USB packet hex dumps",
    )
    parser.add_argument(
        "--list-ports",
        action="store_true",
        help="List available MIDI output ports and exit",
    )
    return parser


def load_config(argv: list[str] | None = None) -> BridgeConfig:
    """Merge defaults, JSON config file, and CLI flags into a BridgeConfig."""
    args = build_arg_parser().parse_args(argv)
    file_cfg = load_json_config(args.config)

    vid = args.vid if args.vid is not None else _parse_int(file_cfg.get("vid"), DEFAULT_VID)
    pid_boot = (
        args.pid_boot
        if args.pid_boot is not None
        else _parse_int(file_cfg.get("pid_bootloader"), DEFAULT_PID_BOOTLOADER)
    )
    pid_midi = (
        args.pid_midi
        if args.pid_midi is not None
        else _parse_int(file_cfg.get("pid_operational"), DEFAULT_PID_OPERATIONAL)
    )
    midi_port = args.port or str(file_cfg.get("midi_port", DEFAULT_MIDI_PORT))
    firmware_path = args.firmware or Path(file_cfg.get("firmware_path", DEFAULT_FIRMWARE_DIR))

    return BridgeConfig(
        vid=vid,
        pid_bootloader=pid_boot,
        pid_operational=pid_midi,
        midi_port=midi_port,
        firmware_path=firmware_path,
        poll_interval_sec=float(file_cfg.get("poll_interval_sec", 1.0)),
        reenum_timeout_sec=float(file_cfg.get("reenum_timeout_sec", 10.0)),
        usb_read_timeout_ms=int(file_cfg.get("usb_read_timeout_ms", 250)),
        debug_midi=bool(args.debug_midi or file_cfg.get("debug_midi", False)),
        debug_usb=bool(args.debug_usb or file_cfg.get("debug_usb", False)),
        list_ports=bool(args.list_ports),
    )
