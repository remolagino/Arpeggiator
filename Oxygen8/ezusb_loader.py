"""Intel HEX parser and Cypress EZ-USB (AN2131) firmware uploader."""

from __future__ import annotations

import logging
from dataclasses import dataclass
from pathlib import Path
from typing import Any

LOGGER = logging.getLogger(__name__)

# Cypress EZ-USB / AN2131 vendor control transfer constants
EZUSB_REQUEST_TYPE_OUT = 0x40
EZUSB_FIRMWARE_LOAD_REQ = 0xA0
EZUSB_CPUCS_ADDR = 0x7F92  # AN2131 CPU Control & Status register
EZUSB_CONTROL_TIMEOUT_MS = 1000

# Intel HEX record types
IHEX_DATA = 0x00
IHEX_EOF = 0x01


@dataclass(frozen=True)
class IntelHexRecord:
    """Single data record from an Intel HEX (.ihx) firmware image."""

    address: int
    data: bytes


def _parse_ihex_line(line: str, line_number: int) -> tuple[int, int, bytes] | None:
    """Parse and validate a single Intel HEX line."""
    stripped = line.strip()
    if not stripped or stripped.startswith(("#", ";")):
        return None
    if not stripped.startswith(":"):
        raise ValueError(f"Line {line_number}: missing ':' prefix in Intel HEX file")

    raw = bytes.fromhex(stripped[1:])
    if len(raw) < 5:
        raise ValueError(f"Line {line_number}: record too short ({len(raw)} bytes)")

    byte_count = raw[0]
    address = (raw[1] << 8) | raw[2]
    record_type = raw[3]
    payload = raw[4 : 4 + byte_count]
    checksum = raw[4 + byte_count]

    if len(raw) != 5 + byte_count:
        raise ValueError(
            f"Line {line_number}: length mismatch (expected {5 + byte_count}, got {len(raw)})"
        )

    computed = (-sum(raw[:-1])) & 0xFF
    if computed != checksum:
        raise ValueError(
            f"Line {line_number}: checksum mismatch (expected 0x{computed:02X}, got 0x{checksum:02X})"
        )

    return record_type, address, payload


def parse_ihx_file(path: Path) -> list[IntelHexRecord]:
    """Parse an Intel HEX (.ihx) file into a list of data records."""
    records: list[IntelHexRecord] = []
    with path.open("r", encoding="ascii") as handle:
        for line_number, line in enumerate(handle, start=1):
            parsed = _parse_ihex_line(line, line_number)
            if parsed is None:
                continue
            record_type, address, payload = parsed
            if record_type == IHEX_DATA:
                records.append(IntelHexRecord(address=address, data=payload))
            elif record_type == IHEX_EOF:
                break
            else:
                LOGGER.debug("Skipping unsupported Intel HEX record type 0x%02X", record_type)

    if not records:
        raise ValueError(f"No data records found in firmware file: {path}")
    return records


def find_firmware_file(firmware_path: Path) -> Path:
    """Resolve a firmware file from either a direct file path or a directory."""
    if firmware_path.is_file():
        return firmware_path
    if firmware_path.is_dir():
        candidates = sorted(firmware_path.glob("*.ihx"))
        if not candidates:
            raise FileNotFoundError(
                f"No .ihx firmware file found in directory '{firmware_path}'. "
                "Place the Oxygen 8 EZ-USB firmware (.ihx) there (see firmware/README.md)."
            )
        if len(candidates) > 1:
            LOGGER.warning(
                "Multiple .ihx files found in '%s'; using '%s'",
                firmware_path,
                candidates[0].name,
            )
        return candidates[0]
    raise FileNotFoundError(f"Firmware path does not exist: {firmware_path}")


def write_ezusb_ram(device: Any, address: int, data: bytes) -> None:
    """Write a chunk of bytes to Cypress EZ-USB internal RAM via control transfer."""
    written = device.ctrl_transfer(
        EZUSB_REQUEST_TYPE_OUT,
        EZUSB_FIRMWARE_LOAD_REQ,
        address,
        0,
        data,
        timeout=EZUSB_CONTROL_TIMEOUT_MS,
    )
    if written != len(data):
        raise IOError(
            f"Short USB control write at 0x{address:04X}: wrote {written}/{len(data)} bytes"
        )


def set_cpu_reset(device: Any, hold_reset: bool) -> None:
    """Assert (True) or release (False) the 8051 CPU reset via CPUCS (0x7F92)."""
    value = bytes([0x01 if hold_reset else 0x00])
    write_ezusb_ram(device, EZUSB_CPUCS_ADDR, value)


def upload_firmware(device: Any, firmware_path: Path) -> int:
    """Upload an Intel HEX firmware image to a Cypress EZ-USB AN2131 device.

    Returns the total number of firmware bytes written.
    """
    resolved_path = find_firmware_file(firmware_path)
    records = parse_ihx_file(resolved_path)
    total_bytes = sum(len(rec.data) for rec in records)

    LOGGER.info(
        "Uploading EZ-USB firmware '%s' (%d records, %d bytes)...",
        resolved_path.name,
        len(records),
        total_bytes,
    )

    set_cpu_reset(device, hold_reset=True)
    for record in records:
        write_ezusb_ram(device, record.address, record.data)
    set_cpu_reset(device, hold_reset=False)

    LOGGER.info("Firmware upload complete; 8051 CPU reset released.")
    return total_bytes
