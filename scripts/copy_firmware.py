# PlatformIO post-build script: copy the built firmware.bin to build/esp32/
# with the version from src/core/AppVersion.h in the filename.
#
# Output: build/esp32/projectMM-<version>.bin
# Example: build/esp32/projectMM-1.0.1.bin
#
# The build/ directory is gitignored, so the file is local only.
# Increment APP_VERSION in src/core/AppVersion.h before each release.
import os, re, shutil
Import("env")

def copy_firmware(source, target, env):
    # Parse APP_VERSION from the header — avoids a separate VERSION file.
    version = "unknown"
    header = os.path.join(env.subst("$PROJECT_DIR"), "src", "core", "AppVersion.h")
    try:
        with open(header) as f:
            for line in f:
                m = re.search(r'#define\s+APP_VERSION\s+"([^"]+)"', line)
                if m:
                    version = m.group(1)
                    break
    except OSError as e:
        print(f"[copy_firmware] warning: could not read AppVersion.h: {e}")

    src = env.subst("${BUILD_DIR}/firmware.bin")
    dst_dir = os.path.join(env.subst("$PROJECT_DIR"), "build", "esp32")
    os.makedirs(dst_dir, exist_ok=True)
    dst = os.path.join(dst_dir, f"projectMM-{version}.bin")
    shutil.copy2(src, dst)
    print(f"[copy_firmware] {dst}")

env.AddPostAction("${BUILD_DIR}/firmware.bin", copy_firmware)
