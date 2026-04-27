"""
inject_build_info.py — PlatformIO pre-script.
Injects APP_VERSION (from library.json), BUILD_DATE, and BUILD_TIME as C
preprocessor defines at the start of each build.
Usage: add `pre:scripts/inject_build_info.py` to extra_scripts in platformio.ini.
"""
import json
import os
from datetime import datetime, timezone

Import("env")  # noqa: F821 — provided by PlatformIO's SConstruct environment

with open(os.path.join(env["PROJECT_DIR"], "library.json")) as _f:  # noqa: F821
    _version = json.load(_f)["version"]

now = datetime.now(timezone.utc)
env.Append(CPPDEFINES=[                     # noqa: F821
    ("APP_VERSION", env.StringifyMacro(_version)),
    ("BUILD_DATE",  env.StringifyMacro(now.strftime("%Y-%m-%d"))),
    ("BUILD_TIME",  env.StringifyMacro(now.strftime("%H:%M:%S"))),
])
