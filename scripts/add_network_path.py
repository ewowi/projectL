"""Add Arduino-ESP32 3.x Network library headers to CPPPATH.

The Network library (provides NetworkInterface.h / Network.h) was added in
Arduino-ESP32 3.x.  pioarduino 55.x does not register it with LDF-readable
metadata, so chain+ mode cannot discover it automatically.  This script uses
PlatformIO's package API to locate the framework directory and adds the
Network/src path directly to the compiler include list.
"""
import os

Import("env")  # noqa: F821 — PlatformIO SConstruct global

try:
    framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")  # noqa: F821
    network_src = os.path.join(framework_dir, "libraries", "Network", "src")
    if os.path.isdir(network_src):
        env.Append(CPPPATH=[network_src])  # noqa: F821
except Exception:
    pass
