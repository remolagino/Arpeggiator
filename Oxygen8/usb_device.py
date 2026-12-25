"""USB device discovery and WinUSB/libusb transport helpers for the Oxygen 8."""

from __future__ import annotations

import logging
import time
from dataclasses import dataclass
from typing import Any

import usb.backend.libusb1 as libusb1
import usb.core
import usb.util

try:
    import libusb_package
except ImportError:
    libusb_package = None  # type: ignore[assignment]

LOGGER = logging.getLogger(__name__)

# Common libusb / WinUSB timeout errno values across platforms
_TIMEOUT_ERRNOS = {110, 10060}


@dataclass
class UsbMidiConnection:
    """Active USB connection to an operational Oxygen 8 MIDI device."""

    device: Any
    interface_number: int
    in_endpoint: Any

    def read_packet(self, timeout_ms: int) -> bytes | None:
        """Read one raw packet from the MIDI IN endpoint; return None on timeout."""
        try:
            data = self.in_endpoint.read(
                self.in_endpoint.wMaxPacketSize,
                timeout=timeout_ms,
            )
            return bytes(data)
        except usb.core.USBTimeoutError:
            return None
        except usb.core.USBError as exc:
            if exc.errno in _TIMEOUT_ERRNOS:
                return None
            raise

    def close(self) -> None:
        """Release claimed USB interface and dispose of libusb resources."""
        try:
            usb.util.release_interface(self.device, self.interface_number)
        except usb.core.USBError:
            pass
        try:
            usb.util.dispose_resources(self.device)
        except usb.core.USBError:
            pass


def get_libusb_backend() -> Any:
    """Resolve the libusb1 backend, preferring libusb-package on Windows."""
    if libusb_package is not None:
        backend = libusb1.get_backend(find_library=libusb_package.find_library)
        if backend is not None:
            return backend
    backend = libusb1.get_backend()
    if backend is None:
        raise RuntimeError(
            "No libusb1 backend found. Install 'libusb-package' (pip install -r requirements.txt)."
        )
    return backend


def find_usb_device(vid: int, pid: int, backend: Any) -> Any | None:
    """Find a USB device matching VID/PID, or return None if not connected."""
    return usb.core.find(idVendor=vid, idProduct=pid, backend=backend)


def wait_for_reenumeration(
    vid: int,
    pid_operational: int,
    backend: Any,
    timeout_sec: float,
    poll_interval_sec: float = 0.25,
) -> Any | None:
    """Wait for the Oxygen 8 to disconnect and re-enumerate under its operational PID."""
    deadline = time.monotonic() + timeout_sec
    while time.monotonic() < deadline:
        dev = find_usb_device(vid, pid_operational, backend)
        if dev is not None:
            return dev
        time.sleep(poll_interval_sec)
    return None


def _find_midi_in_endpoint(cfg: Any) -> tuple[int, Any]:
    """Locate the first Bulk or Interrupt IN endpoint across all interfaces."""
    for intf in cfg:
        for ep in intf:
            direction = usb.util.endpoint_direction(ep.bEndpointAddress)
            transfer_type = usb.util.endpoint_type(ep.bmAttributes)
            if direction == usb.util.ENDPOINT_IN and transfer_type in (
                usb.util.ENDPOINT_TYPE_BULK,
                usb.util.ENDPOINT_TYPE_INTR,
            ):
                return intf.bInterfaceNumber, ep
    raise RuntimeError("No Bulk/Interrupt IN endpoint found on Oxygen 8 USB device.")


def open_midi_connection(device: Any) -> UsbMidiConnection:
    """Configure the operational Oxygen 8 device and claim its MIDI IN interface."""
    try:
        device.set_configuration()
    except usb.core.USBError as exc:
        LOGGER.debug("set_configuration() skipped or already set: %s", exc)

    cfg = device.get_active_configuration()
    interface_number, in_endpoint = _find_midi_in_endpoint(cfg)
    usb.util.claim_interface(device, interface_number)

    LOGGER.info(
        "Opened Oxygen 8 USB interface %d (IN endpoint 0x%02X, max packet %d bytes).",
        interface_number,
        in_endpoint.bEndpointAddress,
        in_endpoint.wMaxPacketSize,
    )
    return UsbMidiConnection(
        device=device,
        interface_number=interface_number,
        in_endpoint=in_endpoint,
    )
