"""Add Arduino-ESP32 WiFi library headers to CPPPATH.

WiFiUDP.h (and its transitive cbuf.h) live in the framework WiFi library.
lib_ldf_mode = chain+ should discover them, but on some ESP32 variants the
LDF scanner does not walk deeply enough through project headers to activate
the WiFi library. Adding WiFi/src to CPPPATH directly fixes the missing-header
error without needing BuildSources (WiFi symbols are already in the precompiled
framework archives).
"""
import os

Import("env")  # noqa: F821 — PlatformIO SConstruct global

try:
    framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")  # noqa: F821
    wifi_src = os.path.join(framework_dir, "libraries", "WiFi", "src")
    if os.path.isdir(wifi_src):
        env.Append(CPPPATH=[wifi_src])  # noqa: F821
except Exception:
    pass
