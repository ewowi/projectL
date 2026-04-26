# Raspberry Pi / Linux SBC Deployment

This page covers running projectMM on Linux single-board computers (SBCs) in the Raspberry Pi 3/4/5 class: boards with a 64-bit ARM CPU, 512 MB+ RAM, a full Linux OS on an SD card, and an Ethernet or WiFi interface.

## Why deploy to a Raspberry Pi?

The ESP32 is an excellent target for projectMM: it is cheap, power-efficient, directly drives LED strips via GPIO, and the RMT peripheral generates bit-perfect WS2812 timing in hardware. But it is a microcontroller, and its processing budget is finite.

A Raspberry Pi is a small Linux computer. The CPU is 10-150x faster than an ESP32 depending on the model, it has gigabytes of RAM instead of hundreds of kilobytes, and it can run the same projectMM binary that runs on a desktop PC. This unlocks:

- **More LEDs at the same frame rate.** A Pi 4 can compute pixel values for tens of thousands of LEDs per frame where an ESP32 tops out in the low thousands.
- **More complex effects.** Shader-style per-pixel math, noise fields, 3D projections, and blending layers that are too slow on an ESP32 become practical on a Pi.
- **GPU-accelerated effects.** The Pi 4 and Pi 5 carry a VideoCore GPU with OpenGL ES 3.1/3.2 compute shader support. Running effects as GLSL compute shaders offloads pixel work to the GPU entirely, leaving the CPU free for other tasks. Projects like [shaderboy](https://github.com/kbob/shaderboy) already render GLSL shaders directly to LED panels from a Pi. The Allwinner H3 (Orange Pi) carries a Mali-400 MP2 GPU, but it only supports OpenGL ES 2.0, which has no compute shaders; GPU-accelerated effects are not available on that family.
- **Network output instead of GPIO output.** A Pi typically drives LED strips by sending Art-Net or DDP packets over Ethernet to dedicated LED controllers (or to ESP32 nodes running projectMM in receiver mode), not by toggling GPIO pins directly. This scales to hundreds of universes across an installation with no wiring constraints on the compute node.
- **Richer infrastructure.** Standard Linux tools: cron, systemd services, rsync, SSH, full Python ecosystem, and so on.

The tradeoff: a Pi costs more, consumes more power, needs a power supply and an SD card, and does not drive WS2812 strips directly with the same hardware simplicity as an ESP32 (see the [WS2812 section](#ws2812-led-strips-on-linux-sbcs) for details).

---

## Platform comparison

The numbers below are estimates based on published clock speeds, core counts, and architecture efficiency. "LED throughput" is a rough figure for how many LEDs can have their RGB values computed per frame at 50 fps (20 ms budget) with a moderately complex effect (per-pixel trigonometry, a few multiplies). Simpler effects run faster; heavy layering or 3D projection runs slower.

"GPIO LED data lines" is the number of independent WS2812-compatible data lines that can be driven directly from the board's own hardware peripherals, using DMA or dedicated silicon rather than CPU bit-banging. On ESP32 this spans RMT, I2S (parallel mode), LCD_CAM, and PARLIO. On Linux SBCs the usable paths are PWM+DMA, SMI+DMA, SPI+DMA, and UART (see the [WS2812 section](#ws2812-led-strips-on-linux-sbcs) for full detail). All platforms can additionally drive unlimited strips via Art-Net or DDP over Ethernet to external controllers.

| Platform | CPU | Cores | RAM | Relative compute | LED throughput at 50 fps (est.) | GPIO LED data lines (direct) | GPU compute shaders |
|----------|-----|-------|-----|:---:|:---:|:---:|:---:|
| ESP32 (classic) | Xtensa LX6, 240 MHz | 2 | 520 KB + 0-8 MB PSRAM | 1x | ~1,000-3,000 | 8 (RMT) or **16** (I2S parallel) | No |
| ESP32-S3 | Xtensa LX7, 240 MHz | 2 | 512 KB + 0-8 MB PSRAM | ~1.5x | ~1,500-4,000 | 8 (RMT) or **16** (LCD_CAM parallel) | No |
| ESP32-C3 | RISC-V, 160 MHz | 1 | 400 KB | ~0.5x | ~400-1,000 | 2 (RMT only) | No |
| ESP32-P4 | RISC-V, 400 MHz | 2 HP + 1 LP | 768 KB + up to 32 MB PSRAM | ~4-6x | ~4,000-12,000 | 8 (RMT est.) or **16** (PARLIO) | No (has PPA hardware pixel accelerator) |
| Orange Pi Zero/One | Cortex-A7, 1.2-1.6 GHz | 4 | 512 MB | ~10-15x | ~10,000-30,000 | up to **7** (2 SPI + 5 UART, no ready library) | No (OpenGL ES 2.0) |
| Raspberry Pi 3B+ | Cortex-A53, 1.4 GHz | 4 | 1 GB | ~15-20x | ~15,000-40,000 | 2 (rpi_ws281x PWM+DMA) or **16** (SMI+DMA) | No (OpenGL ES 2.0) |
| Raspberry Pi 4B | Cortex-A72, 1.8 GHz | 4 | 1-8 GB | ~40-60x | ~40,000-100,000 | 2 (rpi_ws281x PWM+DMA) or **16** (SMI+DMA) | Yes (OpenGL ES 3.1) |
| Raspberry Pi 5 | Cortex-A76, 2.4 GHz | 4 | 4-8 GB | ~100-150x | ~80,000-200,000 | up to **28** (RP1 PIO, any GPIO; PIOLib) | Yes (OpenGL ES 3.2) |
| PC (desktop) | x86-64, 3-5 GHz | 4-16+ | 8-64 GB | ~300-1000x | millions (CPU bound) | 0 direct (Art-Net/DDP only) | Yes (full OpenGL/Vulkan) |

Notes:
- Bold figures in the "GPIO LED data lines" column indicate the maximum achievable using the highest-channel hardware path. Lower-channel paths (RMT, PWM) are simpler to set up but parallelise less.
- GPU compute shader throughput on Pi 4/5 can be an additional order of magnitude on top of the CPU figure, depending on shader complexity and memory bandwidth. A 3840 LED matrix running a full GLSL noise shader is realistic on a Pi 4.
- PSRAM on ESP32-S3 and ESP32-P4 extends the pixel buffer size but does not increase compute speed; the CPU clock is the bottleneck, not the buffer.
- ESP32-P4 has a hardware 2D Pixel Processing Accelerator (PPA) for rotation, scaling, and alpha blending, and H.264 encoding at 1080p@30fps. It has no built-in WiFi or Bluetooth and is designed to pair with an ESP32-C5/C6 for connectivity. The RMT channel count is estimated; verify against the ESP32-P4 Technical Reference Manual.
- Raspberry Pi 5 uses the RP1 I/O chip, which breaks the rpi_ws281x DMA path from Pi 3/4. PIOLib is the current replacement (see the WS2812 section).

---

## What is in scope

- Raspberry Pi 3, 4, and 5
- Raspberry Pi Zero 2 W (quad-core ARM Cortex-A53, runs Raspberry Pi OS Lite)
- Orange Pi Zero (Allwinner H3, 512 MB, 26-pin GPIO, 2017)
- Orange Pi One (Allwinner H3, 512 MB, 40-pin GPIO, 2015-2016)
- Any Armbian-supported or Debian/Ubuntu-compatible ARM64/ARMv7 SBC

## What is out of scope

**Raspberry Pi Pico** is a microcontroller (RP2040, no Linux, no heap allocator, bare-metal only). It is not supported and has nothing in common with the Linux-SBC path described here.

---

## Orange Pi boards

### Orange Pi Zero

- SoC: Allwinner H3 (quad-core Cortex-A7, 1.2 GHz)
- RAM: 512 MB DDR3
- GPIO: 26-pin header
- Video: mini HDMI
- Network: 100 Mbps Ethernet, 802.11 b/g/n WiFi
- Released: 2017

OS image (Armbian): [https://www.armbian.com/orange-pi-zero/](https://www.armbian.com/orange-pi-zero/)

### Orange Pi One

- SoC: Allwinner H3 (quad-core Cortex-A7, 1.6 GHz)
- RAM: 512 MB DDR3
- GPIO: 40-pin header
- Video: full HDMI
- Network: 100 Mbps Ethernet (no built-in WiFi)
- USB: 1x USB-A, 1x micro-USB (OTG/power)
- Storage: microSD
- Released: 2015-2016
- Note: ships with a heatsink; the 1.6 GHz clock requires active cooling under sustained load

OS image (Armbian): [https://www.armbian.com/orange-pi-one/](https://www.armbian.com/orange-pi-one/)

**Armbian is the recommended distro for all Allwinner H3 boards.** The official Orange Pi images are outdated and lack hardware support patches that Armbian carries.

---

## Flashing the SD card

1. Download the Armbian image for your board from the links above (choose the "Minimal" or "Server" variant; desktop is not needed).
2. Flash to a microSD card (8 GB minimum, Class 10 or better):
   ```sh
   # macOS/Linux — replace /dev/sdX with your card device
   xzcat Armbian_*.img.xz | sudo dd of=/dev/sdX bs=4M status=progress
   sync
   ```
   Or use [Balena Etcher](https://etcher.balena.io/) for a GUI option.
3. Insert the card, connect Ethernet, and power on.
4. First-boot setup: SSH in as `root` (default password `1234`), then follow the prompts to set a new password and create a normal user account.

---

## Building and running projectMM

projectMM builds as a standard CMake project on any Linux host. The same binary that runs on PC runs on an SBC.

### Prerequisites

```sh
sudo apt update
sudo apt install -y git cmake g++ python3
```

### Clone and build

```sh
git clone https://github.com/ewowi/projectMM.git
cd projectMM
python3 deploy/build.py -target pc
```

The binary lands in `deploy/build/pc/projectMM`.

### Run the server

```sh
cd deploy/build/pc
./projectMM
```

The server listens on port 80 by default. Open `http://<board-ip>/` in a browser to reach the UI.

State is stored relative to the binary's working directory in `state/`. The directory is created automatically on first run.

---

## WS2812 LED strips on Linux SBCs

### The timing problem

WS2812 / NeoPixel strips communicate at 800 kHz with per-bit timing tolerances of roughly ±150 ns. A general-purpose Linux kernel is not real-time: scheduler jitter is typically 50-200 µs, which is two orders of magnitude larger than the tolerances WS2812 requires. You cannot drive WS2812 directly from a GPIO pin with `digitalWrite`-style toggling in userspace on a Linux SBC.

### Hardware peripheral paths on Raspberry Pi (BCM2835 / BCM2711, Pi 3 and 4)

All of these paths use the BCM DMA engine to move pre-encoded bit patterns to a hardware peripheral FIFO with no CPU involvement once the transfer is started. Scheduler jitter on the CPU is irrelevant because the DMA controller runs independently.

**PWM + DMA — 2 strips (rpi_ws281x)**

The standard approach. The BCM PWM peripheral has two independent channels:

- PWM0: GPIO 12 or GPIO 18
- PWM1: GPIO 13 or GPIO 19

The [rpi_ws281x](https://github.com/jgarff/rpi_ws281x) library encodes each WS2812 bit as 3 PWM clock cycles at 2.4 MHz and feeds the result to the PWM FIFO via DMA. A Python wrapper (`pip install rpi-ws281x`) provides a higher-level API. Limitations: PWM is shared with the 3.5 mm audio output (driving LEDs disables it), and only one GPIO per channel is active at a time.

**PCM + DMA — 1 strip (rpi_ws281x)**

rpi_ws281x also supports PCM (I2S) mode on GPIO 21. Useful when the two PWM pins are already in use for something else, but limited to a single strip.

**SPI + DMA — 1-2 strips**

Configure the SPI peripheral at 2.4 MHz and encode each WS2812 bit as 3 SPI bits (1 = `110`, 0 = `100`). The SPI hardware FIFO clocks out bits with DMA, giving jitter-free timing on SPI0 MOSI (GPIO 10) and SPI1 MOSI (GPIO 20, via the AUX SPI). Two independent strips are possible this way without conflicting with audio. No ready-made library as polished as rpi_ws281x, but the encoding is straightforward to implement.

**SMI + DMA — up to 16 strips**

The BCM Secondary Memory Interface (SMI) is a parallel bus peripheral normally used for LCD panels and SRAM. With DMA it can clock out 8 or 16 bits in parallel on the SD0-SD15 header pins, all bit-perfect and jitter-free. This is the highest-channel option on Pi 3/4 and the approach described in [Raspberry Pi 16-channel WS2812 driver](https://iosoft.blog/2020/09/29/raspberry-pi-multi-channel-ws2812/) (16 × 1000 LEDs has been demonstrated). No mainstream package wraps it; expect to integrate the SMI DMA code as a C library in your project.

Key caveat shared by all BCM paths: GPIO outputs are 3.3 V. WS2812 data lines nominally require 5 V logic. A level shifter (e.g. 74AHCT125) between each GPIO output and the strip data line is required for reliable operation, especially over longer cable runs.

### Hardware peripheral paths on Raspberry Pi 5 (RP1)

The Pi 5 routes all GPIO through a new I/O chip called the RP1 (a custom Raspberry Pi silicon device, not the RP2040). The RP1 breaks rpi_ws281x and SMI entirely — those libraries rely on BCM register maps and DMA channels that no longer exist.

What the RP1 does have is **PIO** (Programmable I/O), the same concept as the RP2040 Pico. The RP1 contains two PIO blocks, each with four state machines, for a total of eight state machines. Each state machine can run an independent WS2812 bit-clock program on any GPIO pin.

**PIOLib** is the official userspace library exposing RP1 PIO from Linux. A [Pi 5 WS2812 example](https://github.com/niklasr22/rpi5-ws2812) using PIOLib is already published. Because PIO state machines can be assigned to any of the 28 accessible GPIO header pins, the theoretical maximum is 28 simultaneous strips (one per GPIO), limited in practice by the 8 state machines and DMA bandwidth. Parallel output — clocking multiple strips from one state machine simultaneously — is also possible, pushing the ceiling higher.

PIOLib is relatively new and the ecosystem of ready-made LED libraries is still maturing compared to rpi_ws281x on Pi 3/4.

### Hardware peripheral paths on Allwinner H3 (Orange Pi Zero / One)

The H3 does not have BCM-style DMA+PWM or SMI, and no library equivalent to rpi_ws281x exists for it. However, its hardware peripherals can still generate jitter-free WS2812 signals using two well-understood encoding tricks:

**SPI + DMA — up to 2 strips**

Configure an SPI bus at 2.4 MHz and encode each WS2812 bit as 3 SPI bits (`110` for 1, `100` for 0). The H3 has two SPI controllers (SPI0 and SPI1), each with DMA support and a hardware FIFO. The SPI peripheral clocks out bits continuously once a DMA transfer starts, so timing is immune to scheduler jitter. Maximum: 2 independent strips (one per SPI bus), one strip per MOSI pin. No ready-made H3 WS2812 library; the encoding logic is around 50 lines of C.

**UART + DMA — up to 5 strips**

Set a UART to 2.4 Mbaud with 8N1 framing. Each transmitted byte produces 10 line-state transitions (start bit + 8 data bits + stop bit); at 2.4 Mbaud each bit is ~417 ns, and 3 bit-periods cover one WS2812 symbol period (1.25 µs). Carefully chosen byte values can represent any WS2812 bit pattern. The H3 exposes 5 UART controllers, each with DMA. This gives up to 5 strips with no external hardware beyond a level shifter. The UART path has the advantage that the Linux kernel already provides a mature tty/DMA driver; you write byte sequences to `/dev/ttyS*` using a custom encoding layer.

**Combined maximum: 7 strips** (2 SPI + 5 UART), all jitter-free via hardware peripherals, without any kernel module or GPU involvement. No polished library wraps this for the H3 yet; this is an area where a projectMM PAL driver would be a meaningful contribution.

**What does not work on H3:** direct PWM-based approaches. The H3 PWM channels are not wired to a DMA-capable FIFO in the same way as BCM. Community experiments with H3 PWM for WS2812 report unreliable timing under OS load.

### FastLED and Linux GPIO: current status and feature request

FastLED's Linux-native build mode (see [Sidenote: FastLED on Pi](#sidenote-fastled-on-pi) below) compiles and runs sketches on Linux but renders to a software framebuffer or a simulated display. It does **not** drive real GPIO pins with WS2812-compatible timing. There is no Linux backend in FastLED that wraps `rpi_ws281x` or any SPI-encoding path.

This is a meaningful gap. A useful feature request to the FastLED project would be:

> **"Linux GPIO backend for WS2812 output (Raspberry Pi and compatible SBCs)"**
>
> FastLED's Linux-native mode currently renders to a virtual display only. Adding a GPIO backend that delegates to `rpi_ws281x` (for BCM-class SoCs) or an SPI-encoding path (for other SBCs) would make FastLED usable as an LED output library on Linux SBCs, not just as a simulator. This would also benefit projectMM, which plans to use FastLED as a pixel output layer on Pi targets.
>
> References:
> - [rpi_ws281x](https://github.com/jgarff/rpi_ws281x) — DMA+PWM backend for BCM2835/BCM2711
> - [Adafruit NeoPixel guide for Raspberry Pi](https://learn.adafruit.com/neopixels-on-raspberry-pi) — covers hardware wiring and the rpi_ws281x Python wrapper
> - FastLED Linux native: `bash compile Blink` (see below)

---

## Desktop Linux and VS Code on SBCs

### Can I run a desktop Linux?

Yes. Armbian ships both a "minimal/server" (headless) and a "desktop" image for most supported boards. You can flash the desktop image, connect a monitor via HDMI, and get a full XFCE or GNOME desktop.

**Practical caveat for 512 MB boards:** The Orange Pi Zero and Orange Pi One each have 512 MB RAM. A desktop environment (XFCE is the lightest practical option) consumes 200-350 MB at idle, leaving little headroom for a browser or IDE. On these boards the headless server image is strongly recommended; access them via SSH from your main machine instead.

Boards with 2 GB+ (Raspberry Pi 4/5, newer Orange Pi models) are comfortable running a desktop.

### VS Code on Pi

VS Code has official ARM64 (aarch64) and ARMv7 (armhf) builds for Linux, available from [code.visualstudio.com](https://code.visualstudio.com/Download). On a Pi 4 or Pi 5 with 4 GB+ RAM and a 64-bit OS it runs acceptably. On 512 MB boards it is not practical (VS Code alone needs roughly 500-800 MB of RAM under load).

Install on Armbian/Raspberry Pi OS:
```sh
# Add Microsoft's apt repo (ARM64 example)
curl -fsSL https://packages.microsoft.com/keys/microsoft.asc | gpg --dearmor -o /usr/share/keyrings/ms.gpg
echo "deb [arch=arm64 signed-by=/usr/share/keyrings/ms.gpg] https://packages.microsoft.com/repos/code stable main" \
  | sudo tee /etc/apt/sources.list.d/vscode.list
sudo apt update && sudo apt install -y code
```

### PlatformIO on Pi

PlatformIO is Python-based and runs on any Linux ARM target. You can install it on a Pi and build ESP32 firmware locally:

```sh
pip3 install platformio
pio run -e esp32dev        # build
pio run -e esp32dev -t upload  # flash (ESP32 connected via USB)
```

Build times are significantly slower than on a modern x86 machine (the Cortex-A7 in H3 is a single-issue in-order core). Expect 3-5x longer compile times compared to a desktop PC. The PlatformIO VS Code extension works on ARM64 VS Code.

### Remote development via VS Code Remote SSH (recommended)

The practical setup for developing on a Pi from a desktop/laptop is **VS Code Remote SSH**: VS Code runs on your main machine, and only a small SSH server-side process (`vscode-server`) runs on the Pi. All editing, IntelliSense, and terminal sessions happen locally in your main VS Code window but operate on the Pi's filesystem.

```
Your Mac/PC  ──SSH──  Orange Pi / Raspberry Pi
VS Code UI           vscode-server + projectMM source
```

This approach works well even on 512 MB boards because the heavy VS Code process stays on your main machine. Install the [Remote - SSH extension](https://marketplace.visualstudio.com/items?itemName=ms-vscode-remote.remote-ssh), add your SBC as an SSH host, and connect.

### Claude Code on Pi

Claude Code (the CLI) is available as an npm package and supports `linux-arm64`. You can install and run it on an ARM64 Pi:

```sh
npm install -g @anthropic-ai/claude-code
claude
```

**Known limitations on ARM:**
- The first-login OAuth flow generates truncated scope parameters on ARM64; the workaround is to authenticate on an x86 machine first and copy the `~/.claude/` credentials directory to the Pi.
- Claude Code needs roughly 4 GB of RAM to run comfortably (Node.js heap + model context). It will technically start on a 1-2 GB board but will be slow.
- On 512 MB boards (Orange Pi Zero / One) it is not viable.

The Claude Code VS Code extension works on ARM64 VS Code and is the easiest path if you are already using VS Code Remote SSH to the Pi: install the extension on your main machine and it will work against the remote session.

### Summary: what is practical vs what is not

| Task | Pi 4/5 (4 GB+) | Orange Pi Zero/One (512 MB) |
|------|:--------------:|:---------------------------:|
| Run projectMM server | Yes | Yes |
| SSH access + headless dev | Yes | Yes |
| VS Code Remote SSH (from main machine) | Yes | Yes |
| Desktop Linux | Yes | Barely (XFCE) |
| VS Code locally on device | Yes | No |
| PlatformIO locally on device | Yes | Limited (slow build) |
| Claude Code CLI locally | Yes (4 GB) | No |
| WS2812 via GPIO (rpi_ws281x) | Pi 3/4 only | No direct equivalent |

---

## Hub75 / Colorcard interface

### What Hub75 panels are

Hub75 is the de-facto electrical standard for large LED matrix panels: the flat-ribbon connector found on P2.5 through P10 panels used in outdoor signage, scoreboards, and stage walls. Panels are available cheaply on AliExpress in common sizes (64x32, 64x64, 128x64 pixels) and can be tiled to build arbitrarily large displays. The Hub75 protocol is parallel and time-multiplexed; driving it directly from a general-purpose SBC is complex and CPU-intensive. Purpose-built "receiver cards" hide this complexity behind an Ethernet interface.

### Colorlight receiver cards

Colorlight is a Chinese manufacturer of commercial LED display control hardware. Two of their receiver cards have been reverse-engineered by the community and are widely used in DIY installations:

- **[Colorlight 5A-75B](https://www.colorlight-led.com/colorlight-5a-75b/)** — 8 Hub75 output ports, Lattice ECP5 FPGA (LFE5U25-F), dual Gigabit Ethernet (in + daisy-chain), ~$15-25.
- **[Colorlight 5A-75E](https://www.colorlight-led.com/colorlight-5a-75e/)** — 8 Hub75 output ports, similar architecture, slightly revised layout. Also ~$15-25.

Both cards contain an ECP5 FPGA running proprietary firmware that accepts pixel data over a raw Layer 2 Ethernet protocol and drives the Hub75 panels with the required timing. Because the ECP5 is supported by open-source toolchains (Yosys, nextpnr, Project Trellis), custom FPGA firmware is also possible but out of scope here.

### The Ethernet protocol

The cards do not speak TCP/UDP. They receive **raw Layer 2 Ethernet frames** with custom EtherTypes (pixel data, sync, brightness, discovery). The protocol was reverse-engineered by the community and is well documented. Key constraints:

- **Gigabit link required.** The card will only negotiate a link at 1000 Mbps. A 100 Mbps port (like the one on Raspberry Pi 3B+ or Orange Pi Zero/One) will not connect at all. Either a Gigabit-capable Ethernet port is needed, or a USB 3.0-to-Gigabit adapter.
- **Frames are broadcasts.** Packets go to all ports on the connected switch segment. Keep the card on a dedicated or VLAN-isolated network.
- **No TCP overhead.** Because it is raw Ethernet, latency is minimal and throughput is very high — a single Gigabit link can easily feed hundreds of Hub75 panels.

### FPP (Falcon Player) as the driver

[FPP (Falcon Player)](https://github.com/FalconChristmas/fpp) is an open-source sequence player and pixel controller that runs on Raspberry Pi and BeagleBone SBCs. It includes a production-quality Colorlight driver ([ColorLight-5a-75.cpp](https://github.com/FalconChristmas/fpp/blob/master/src/channeloutput/ColorLight-5a-75.cpp)) that opens a raw socket, encodes pixel rows into the proprietary frame format, and calls `sendmmsg()` to blast frames to the card with minimal overhead.

FPP is the most widely used and community-tested implementation for driving Colorlight cards from an SBC. The Christmas lighting community in particular has built extensive guides around it (FPP + xLights as the sequencer, with Colorlight cards for large matrix installations).

**Is FPP the only software that can drive these cards?**

No, FPP is not uniquely capable here. Because the protocol is fully reverse-engineered and documented, several independent implementations exist:

- [kostaman/LED_Matrix-1](https://github.com/kostaman/LED_Matrix-1) — a standalone Linux driver inspired by FPP that sends L2 Ethernet packets directly; targets Linux SBCs without needing the full FPP stack.
- [haraldkubota/colorlight](https://github.com/haraldkubota/colorlight) — protocol implementations in Dart and TypeScript/Deno with detailed protocol documentation.

What makes FPP stand out is its maturity, active maintenance, wide hardware support, and integration with sequencing software (xLights). The protocol itself is not proprietary to FPP.

### Relevance to projectMM

The natural integration point for projectMM is to treat a Colorlight card as an output device: projectMM computes the pixel buffer on the Pi (or drives effects), then sends frames to the Colorlight card via the raw Ethernet protocol. The PAL (platform abstraction layer) in projectMM would need a `ColorlightOutput` driver that wraps the raw socket logic from FPP or LED_Matrix-1.

This path is particularly interesting because:

- Hub75 panels are far cheaper per pixel than WS2812 strips at large scales.
- A Pi 4 or Pi 5 can compute and stream frames fast enough to fill multiple chained Colorlight cards.
- No GPIO wiring complexity: just an Ethernet cable from the Pi to the card (via a dedicated switch or a USB Gigabit adapter if the Pi's onboard port is 100 Mbps only).
- The 5A-75B's 8 Hub75 ports each support chains of panels; a single card can drive a display with hundreds of thousands of pixels.

### USB-to-Gigabit adapter on 100 Mbps boards

Raspberry Pi 3B+, Orange Pi Zero, and Orange Pi One all have 100 Mbps Ethernet, which will not link up with the Colorlight card. Options:

- **USB 3.0 Gigabit adapter**: plugs into a USB 3.0 port, negotiates a 1000 Mbps link with the card. Actual throughput is limited by USB bandwidth (~300 Mbps usable), but the Colorlight protocol is compact enough that this is rarely the bottleneck. Confirmed to work in the FPP community.
- **Gigabit switch in the middle**: connect the Pi's 100 Mbps port to a cheap Gigabit switch; connect the Colorlight card to the switch. The switch handles the speed mismatch. This adds latency but works with any Pi or SBC.
- **Upgrade to a Gigabit-capable board**: Raspberry Pi 4 and 5 have native Gigabit Ethernet and connect directly to the Colorlight card without adapters.

---

## Sidenote: FastLED on Pi

FastLED has experimental Linux-native support that lets you compile and run sketches directly on a Pi without a microcontroller. The following instructions come from FastLED:

```sh
curl -LsSf https://astral.sh/uv/install.sh | sh
git clone https://github.com/fastled/fastled
cd fastled
bash compile Blink
```

`uv` is a fast Python package manager from [astral.sh](https://astral.sh). The `compile` script uses it to pull dependencies and then cross-compiles the sketch for Linux ARM.

Note: this mode renders to a virtual/software display. It does **not** output to real GPIO pins. See the [WS2812 section](#ws2812-led-strips-on-linux-sbcs) above for the current hardware output situation.
