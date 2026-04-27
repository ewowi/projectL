# PlatformIO extra_script: install git hooks before the build.
# Mirrors what CMakeLists.txt does on configure, so the hook is set up
# regardless of which build path a contributor uses.
import subprocess

Import("env")

try:
    subprocess.run(
        ["git", "config", "core.hooksPath", ".githooks"],
        check=True, capture_output=True
    )
    print("Git hooks configured: .githooks")
except Exception as e:
    print(f"Warning: could not configure git hooks: {e}")
