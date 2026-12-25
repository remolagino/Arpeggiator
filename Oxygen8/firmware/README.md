# Oxygen 8 (V1) EZ-USB Firmware

Place the Oxygen 8 / Keystation Intel HEX firmware file (`.ihx`) in this directory.

## How to obtain the `.ihx` file

The Oxygen 8 (V1) uses the Cypress EZ-USB AN2131 microcontroller and requires firmware to be uploaded to its RAM on every power-up.

1. Download the open-source **midisport-firmware** package (maintained by Clemens Ladisch / ALSA project) from SourceForge (`usb-midi-fw`) or a Linux distro package (`midisport-firmware`).
2. Extract the archive and locate the Keystation / Oxygen 8 firmware file:
   - `MidiSportKS.ihx` (most common for Oxygen 8 V1 / Keystation, PID `0x1014` -> `0x1015`)
3. Copy `MidiSportKS.ihx` into this `firmware/` folder.

> If you have multiple `.ihx` files here, pass the exact file with `--firmware firmware/MidiSportKS.ihx` or set `"firmware_path"` in `config.json`.
