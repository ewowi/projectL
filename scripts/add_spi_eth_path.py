"""Add Arduino-ESP32 SPI library headers + sources for Ethernet builds.

ETH.h (Ethernet library) includes SPI.h transitively. With lib_ldf_mode=chain+,
the LDF discovers and compiles ETH.cpp when Pal.h includes ETH.h. However, SPI.h
is found via CPPPATH (added here), which means the LDF never needs to discover the
SPI library directory — so SPI.cpp is never compiled despite SPI symbols being
referenced by ETH.cpp for W5500 SPI transactions.

Fix: keep SPI/src in CPPPATH for header resolution, and use BuildSources to
explicitly compile SPI.cpp. ETH.cpp is intentionally NOT added via BuildSources
because the LDF already compiles it (adding it again causes duplicate-symbol errors).

Only activated when PMM_ETH_LAN8720 or PMM_ETH_W5500 is defined.
"""
import os

Import("env")  # noqa: F821 — PlatformIO SConstruct global

# Check if any Ethernet PHY flag is present in build flags.
flags = env.get("BUILD_FLAGS", [])  # noqa: F821
eth_flag = any("PMM_ETH_LAN8720" in str(f) or "PMM_ETH_W5500" in str(f) for f in flags)
if not eth_flag:
    defs = [str(d) for d in env.get("CPPDEFINES", [])]  # noqa: F821
    eth_flag = any("PMM_ETH_LAN8720" in d or "PMM_ETH_W5500" in d for d in defs)

if eth_flag:
    try:
        framework_dir = env.PioPlatform().get_package_dir("framework-arduinoespressif32")  # noqa: F821

        # Add headers for both libraries (required so ETH.h can find SPI.h).
        for lib in ("SPI", "Ethernet"):
            src_dir = os.path.join(framework_dir, "libraries", lib, "src")
            if os.path.isdir(src_dir):
                env.Append(CPPPATH=[src_dir])  # noqa: F821

        # Explicitly compile SPI.cpp via BuildSources. The LDF does not discover SPI
        # as a library because SPI.h is satisfied via CPPPATH above; without this call
        # SPIClass symbols are undefined at link time for the W5500 SPI path.
        spi_src_dir = os.path.join(framework_dir, "libraries", "SPI", "src")
        if os.path.isdir(spi_src_dir):
            env.BuildSources(  # noqa: F821
                os.path.join("$BUILD_DIR", "lib_spi"),
                spi_src_dir,
            )
    except Exception as e:
        print(f"[add_spi_eth_path] warning: {e}")
