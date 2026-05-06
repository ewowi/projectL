"""Add Arduino-ESP32 3.x Network library headers to CPPPATH.

The Network library (provides NetworkInterface.h / Network.h) was added in
Arduino-ESP32 3.x.  pioarduino 55.x does not register it with LDF-readable
metadata, so chain+ mode does not always discover it via direct lib_deps.
Adding Network/src to CPPPATH ensures headers are found during compilation.

Symbols are compiled by the LDF once it follows the include chain through
WiFiUdp.h -> NetworkUDP.h (chain+ mode).  BuildSources is intentionally NOT
called here: doing so caused duplicate-symbol linker errors when the LDF also
compiled Network (which it does once WiFiUdp.h is included with the correct
case on a case-sensitive filesystem).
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
