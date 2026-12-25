# Oxygen 8 (V1) User-Space USB-to-MIDI Bridge for Windows 11

A lightweight, pure user-space Python bridge that initializes a **Midiman / M-Audio Oxygen 8 V1** (Cypress EZ-USB AN2131) over **WinUSB**, reads raw USB-MIDI packets, and forwards standard MIDI messages to a virtual MIDI port (`Oxygen8 Bridge` via **loopMIDI**) for **FL Studio** or any other DAW—no legacy Windows kernel driver required.

## Project Structure

- `bridge.py` — Main CLI entry point, hot-plug reconnect loop, and MIDI streaming orchestration
- `ezusb_loader.py` — Intel HEX (`.ihx`) parser and Cypress AN2131 USB control transfer firmware uploader
- `oxygen8_parser.py` — Raw USB-MIDI packet parser (Note On/Off, Pitch Bend, Mod Wheel, CC knobs, Program Change, Sustain, SysEx)
- `usb_device.py` — `pyusb` / `libusb1` device discovery, re-enumeration wait, and Bulk/Interrupt IN transport
- `midi_output.py` — `python-rtmidi` virtual MIDI output port wrapper
- `config.py` & `config.json` — Configuration loading and CLI flags
- `firmware/` — Drop your `.ihx` firmware file here (see [firmware/README.md](firmware/README.md))

---

## Step-by-Step Windows 11 Setup

### 1. Install WinUSB via Zadig (Bootloader PID)

1. Plug in your Oxygen 8 V1 via USB and turn it on.
2. Download and run **Zadig** (as Administrator).
3. Click **Options → List All Devices**.
4. Select your Oxygen 8 / Midiman device and verify its USB ID:
   - **VID:** `0763`
   - **Pre-firmware (Bootloader) PID:** `1014` *(note it down if yours differs)*
5. Set the target driver to **WinUSB** and click **Install Driver** (or **Replace Driver**).

### 2. Add the EZ-USB Firmware (`.ihx`)

1. Obtain `MidiSportKS.ihx` from the open-source `midisport-firmware` package (see [firmware/README.md](firmware/README.md)).
2. Place `MidiSportKS.ihx` inside the `firmware/` folder.

### 3. Install loopMIDI and Create the Virtual Port

1. Download and install **loopMIDI** by Tobias Erichsen.
2. Open loopMIDI, type `Oxygen8 Bridge` in the **New port-name** field, and click **+** to create the port.
3. Leave loopMIDI running in the system tray.

### 4. Install Python Dependencies

Requires **Python 3.11+**:

```powershell
python -m venv .venv
.\.venv\Scripts\Activate.ps1
pip install -r requirements.txt
```

Verify that `Oxygen8 Bridge` is visible:

```powershell
python bridge.py --list-ports
```

### 5. First Run & WinUSB Setup for Operational PID (`0x1015`)

1. Run the bridge with debug logging enabled:
   ```powershell
   python bridge.py --debug-midi
   ```
2. The bridge will detect the Oxygen 8 in bootloader mode (`0x0763:0x1014`), upload the `.ihx` firmware, and wait for re-enumeration under `0x0763:0x1015`.
3. **First time only:** When Windows detects the re-enumerated device (`0x0763:0x1015`), open **Zadig** again (**Options → List All Devices**), select the operational Oxygen 8 (`VID 0763 / PID 1015`), and install **WinUSB** for it as well.
4. Once WinUSB is installed for both PIDs, the bridge will automatically connect and print incoming MIDI events as you play keys, turn knobs, or move the pitch/mod wheels.

### 6. Configure FL Studio

1. Open **FL Studio** → **Options → MIDI Settings**.
2. Under **Input**, select **Oxygen8 Bridge**.
3. Toggle **Enable** on (Controller type: `(generic controller)`).
4. Play keys and tweak the 8 rotary knobs—MIDI activity should appear immediately.

---

## CLI Options & Configuration

All defaults can be customized in `config.json` or overridden via CLI flags:

```powershell
python bridge.py --debug-midi              # Print decoded MIDI events in real time
python bridge.py --debug-usb               # Also print raw USB packet hex dumps
python bridge.py --port "Oxygen8 Bridge"   # Override target loopMIDI port name
python bridge.py --firmware firmware/MidiSportKS.ihx
python bridge.py --pid-boot 0x1014 --pid-midi 0x1015
python bridge.py --list-ports              # List available MIDI output ports
```

## Running Unit Tests

```powershell
python -m unittest test_oxygen8_bridge.py -v
```
