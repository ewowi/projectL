"""Add Arduino-ESP32 3.x Network library headers to CPPPATH.

The Network library (provides NetworkInterface.h / Network.h) was added in
Arduino-ESP32 3.x.  pioarduino 55.x does not register it with LDF-readable
metadata, so chain+ mode cannot discover it automatically.  This script uses
PlatformIO's package API to locate the framework directory and adds the
Network/src path directly to the compiler include list.

Neither classic ESP32 (xtensa-esp32) nor ESP32-S3 precompiled archives include
Network symbols (NetworkInterface, NetworkEvents, NetworkUDP, NetworkManager),
so BuildSources compiles them from source for all ESP32 variants.
"""
import os

Import("env")  # noqa: F821 — PlatformIO SConstruct global

try:
    framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")  # noqa: F821
    network_src = os.path.join(framework_dir, "libraries", "Network", "src")
    if os.path.isdir(network_src):
        env.Append(CPPPATH=[network_src])  # noqa: F821
        env.BuildSources(  # noqa: F821
            os.path.join("$BUILD_DIR", "extra_Network"),
            network_src,
        )
except Exception:
    pass
