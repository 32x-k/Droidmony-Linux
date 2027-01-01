# Build and run Droidmony on Linux

[Japanese guide](README.md) · [简体中文](BUILD.zh.md) · [Software and credits](../THIRD_PARTY.md#linux-x86_64-port) · [Distribution notes in Japanese](LICENSE-AUDIT.md)

Clone this fork into a new directory and run the commands below from its root.

## Prerequisites

Use x86_64 Linux with unprivileged user namespaces, OverlayFS and a private procfs. We tested the build with CachyOS, bubblewrap 0.13.1, Clang/LLD 23, Python 3, PySide6 and JDK 21. Install Git, Bash, GCC, G++, GNU tar, xz, patch, bubblewrap, LLVM tools, CMake, Ninja, QEMU build dependencies, Kotlin, glslangValidator and curl. If you use the Kotlin compiler from Gradle 9.4.1, point `KOTLIN_LIB` at Gradle’s `lib` directory.

## First run

Choose one of the two methods below. Run the commands from the root of a fresh clone. Replace `/path/to/firmware.zip` with the path to your firmware ZIP in either example.

The default setup uses the ARM64 renderer.

```sh
./setup /path/to/firmware.zip
./start
```

For direct rendering on the host CPU, install Mesa Lavapipe before running these commands.

```sh
./setup --native /path/to/firmware.zip
./start --pc native
```

To reopen the main window, run `./start` for ARM64 rendering or `./start --pc native` for direct rendering on the host CPU.

The guest connects to the Internet by default. For an isolated LAN, append `--local` to the start command. When the main window opens, choose a network mode above the Start button, then click Start. Closing the main window leaves the guest running. Run `linux/stop pc` to shut it down.

Press F9 in the main window to show or hide startup progress. To track startup progress, running processes, CPU usage and memory usage in a separate window, run `python3 linux/monitor.py` in another terminal.

If you already set up the ARM64 renderer, you can add direct rendering on the host CPU by installing Mesa Lavapipe and running `linux/lavapipe`.

## Manual build and tests (skip if you used setup)

The `linux/chip` command uses the compiler tools in `/usr/bin`. It downloads pinned OpenHarmony sources and libc++ headers, checks their SHA-256 hashes and builds the three virtual security chip drivers. The command won’t overwrite an existing `build/linux/chip` directory. To rebuild the drivers, use a fresh checkout.

```sh
set -e
linux/chip
DM_QEMU_LTO=0 linux/build
linux/test
linux/test-tb
linux/test-status
linux/test-view
linux/test-language
linux/test-clean
linux/test-board
```

## Boot a local image

The Linux scripts read firmware from disk. Replace `/path/to/local-package.zip` with the path to your MateBook Pro HAD-W24 7.0.0.105 SP10 package. Obtain and use the firmware at your own risk. Only run trusted images. You’ll need about 12 GB for the firmware archive alone, plus space for extraction, builds and profiles.

The last command boots a temporary profile, opens the language picker and shuts the guest down.

```sh
set -e
linux/firmware extract /path/to/local-package.zip build/linux/stock
linux/firmware loader build/linux/stock/root build/linux/loader
linux/drivers
linux/software
linux/test --stock build/linux/stock/root --loader build/linux/loader --software --board --audio --network
linux/test-boot --renderer arm64 --timeout 540
```

The menu above the start button lets you choose a network mode. All PC renderers use the host’s Internet connection by default. Install `ip`, `unshare` and `pasta` and make sure `/dev/net/tun` is available. The guest can reach your LAN and may send device identifiers to external services. Add `--local` for isolated Ethernet or `--offline` for no network interface. Initial setup may stop at the network screen without Ethernet.

To start an interactive session, run `linux/view --pc arm64 --profile arm-demo` and click the start button.

Closing the main window leaves the guest running. Run `linux/stop arm-demo` to shut it down. If you chose a different profile, replace `arm-demo` with its name.

| Key | Action |
| --- | --- |
| F8 | Switch between touch and mouse input |
| F9 | Show or hide startup progress in the main window |
| F12 | Turn the display off or wake it |

Without F12, turn off the display from the status panel and click the button in the center of the screen to wake it.

## Window language

The main and monitoring windows follow the host language for English, Japanese and Simplified Chinese. Other languages fall back to English. To override the language for either window, pass `--lang en`, `--lang ja` or `--lang zh`. This setting leaves the language inside HarmonyOS unchanged. Command-line help and diagnostics are in English.

## Optional native CPU rendering

After `linux/software` finishes, install Mesa Lavapipe (`libvulkan_lvp.so`) and `readelf` on the host. The guest shares the host process’s address space, so use a trusted image and keep personal data out of the new profile.

The last command opens the main window. If the screen fails to render, return to the ARM64 renderer with `linux/view --pc arm64 --profile arm-demo`.

```sh
set -e
linux/lavapipe
linux/lavapipe --batch
linux/test-render-licenses --mode normal
linux/test-render-licenses --mode batch
linux/test --stock build/linux/stock/root --loader build/linux/loader --software --native-cpu --batch
linux/test-boot --renderer native --timeout 540
linux/view --pc native --profile cpu-demo --seconds 1800
```

For the offline setup shown in the README, use `linux/view --pc native --local --profile offline-demo --seconds 1800` with a fresh profile. On the HUAWEI ID sign-in screen, select “Create account or reset password”, then “Maybe later” and “Don’t use HUAWEI ID”.

## Experimental AMD RADV

After `linux/software`, install host Mesa RADV, pkg-config, Linux UAPI headers and libdrm_amdgpu development files. These commands build the adapter and test the startup checks without accessing a GPU.

```sh
linux/lavapipe --igpu
linux/test-render-licenses --mode igpu
linux/test-igpu-guard
```

Use `linux/view --pc igpu --profile radv-demo` only with trusted images and a fresh test profile. Pressing Start uses the GPU and exposes one render node to the guest. This can affect other applications using the GPU. We haven’t tested this build on hardware.

Leave `DM_FAST` and `DM_BATCH` off. Before each boot the launcher checks three things.

1. The extraction record must say `HAD-W24 7.0.0.105`. This record cannot verify authenticity or the service pack.
2. The host must expose exactly one accessible Strix Halo render node (`1002:1586`) using amdgpu and RADV.
3. Memory sharing over DMA-BUF and image layout tests must pass. A temporary guest must render 4,096 pixels correctly.

If any check fails, the PC stays off. Hover over the start button to find the log. You can switch back to CPU rendering with `linux/view --pc arm64 --profile arm-demo`. Driver failures are still possible after startup.
