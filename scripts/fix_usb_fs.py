Import("env")
import os

# Arduino-ESP32's built-in USB library compiles USBMSCFS.cpp / USBHostMSC.cpp,
# which include FS.h even when only USBMIDI is used. Ensure the built-in FS
# library headers are visible when building the USB library.
framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")
if framework_dir:
    fs_src = os.path.join(framework_dir, "libraries", "FS", "src")
    if os.path.isdir(fs_src):
        env.Append(CPPPATH=[fs_src])
