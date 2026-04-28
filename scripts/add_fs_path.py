"""Add Arduino-ESP32 3.x FS library headers to CPPPATH.

LittleFS.h includes FS.h, but when LDF compiles framework-internal libraries
as separate units the FS/src path is not guaranteed to be on the include list.
This script adds it directly, mirroring the fix for the Network library.
"""
import os

Import("env")  # noqa: F821 — PlatformIO SConstruct global

try:
    framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")  # noqa: F821
    fs_src = os.path.join(framework_dir, "libraries", "FS", "src")
    if os.path.isdir(fs_src):
        env.Append(CPPPATH=[fs_src])  # noqa: F821
except Exception:
    pass
