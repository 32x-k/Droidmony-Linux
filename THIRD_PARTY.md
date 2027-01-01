# Credits and third-party licenses

Droidmony uses the [AGPL-3.0](LICENSE). The components below and changes to them retain their own licenses. For example, `chip/msh.patch` uses Apache 2.0 and `drivers/mesa/mesa.patch` uses MIT.

In the Android app, Settings › Licenses lists the notices stored in `app/src/main/assets/licenses/`.

## Linux x86_64 port

Thanks to the developers of [NarYuki/Droidmony](https://github.com/NarYuki/Droidmony) for the runtime, Binder implementation, virtual devices and firmware tools used in this port.

Special thanks to [HansonHe-UW/Macmony](https://github.com/HansonHe-UW/Macmony) for the CPU rendering adapter, tests and Alpine package list, and to [tiann/iDroid](https://github.com/tiann/iDroid) for inspiring Droidmony.

QEMU linux-user translates AArch64 code. Linux namespaces, bubblewrap and OverlayFS isolate the guest. Mesa Lavapipe and LLVM provide software rendering, and PySide6 and Qt handle the viewer and input. The Macmony adapter uses the [v0.2.0 driver snapshot](https://github.com/NarYuki/Droidmony/tree/0cf79837cbbf22e7ff7d093abc5422316e1a81e4) alongside the v0.3.0 runtime.

On 2027-01-01, this fork changed the runtime and display drivers to support x86_64 Linux. See the [Linux inventory and release checklist](linux/LICENSE-AUDIT.md) for the exact patch targets, versions and limits of the review.

The original Mesa adapter code in `linux/lvp.c`, `linux/lvp.py`, `linux/lvp_batch.h` and `linux/radv_caps.h` is available under AGPL-3.0-only OR [MIT](licenses/Renderer-MIT.txt). Use the MIT option for the QEMU combination. The generated bindings use the [Khronos MIT option](licenses/Khronos-MIT.txt) for vk.xml. Preserve both notices. These grants do not relicense Droidmony, Macmony, QEMU, Mesa or the Vulkan C headers.

The optional native renderers use separately installed Mesa Lavapipe or RADV. The AMD path also uses [libdrm_amdgpu](https://gitlab.freedesktop.org/mesa/drm) in the host probe and scanout helper and [Linux UAPI](https://www.kernel.org/doc/html/latest/process/license-rules.html) for DMA-BUF. Keep the [per-file Mesa terms](https://docs.mesa3d.org/license.html) and upstream driver notices. The guest ICD adaptation in `linux/radv.py` retains the upstream terms. The libraries each driver loads depend on how it was built. Check those dependencies separately before distributing binaries. This source package includes no host driver or compiled adapter.

| Component | Use | Upstream terms |
|---|---|---|
| [OpenHarmony sources](chip/sources.txt) and [libc++ 15.0.7](https://github.com/llvm/llvm-project/tree/llvmorg-15.0.7/libcxx) | `linux/chip` uses the upstream build scripts and [patch](chip/msh.patch) to build PIN, user authentication and HUKS drivers locally | See the OpenHarmony and LLVM entries below. The compiled drivers are not bundled |
| Alpine openssl-dev 3.5.10-r0 | AArch64 headers for the virtual security chip | [OpenSSL](https://openssl-library.org/source/license/), Apache-2.0 |
| [QEMU 11.1.4](https://github.com/qemu/qemu/blob/d82d183997549b1c62836a19621dad1cb48fbaf5/LICENSE) | Three source patches under `linux/`, applied to a separate checkout | Emulator as a whole under [GPL v2](licenses/GPL-2.0.txt). Affected files include GPL-2.0-or-later and [LGPL-2.1-or-later](licenses/LGPL-2.1.txt) |
| [Macmony](https://github.com/HansonHe-UW/Macmony/tree/755ca9efca03c82ad963344f9f8c7cf9d530b7f7) | Adapter, tests and package lock fetched by `linux/software` | AGPL-3.0 with separate third-party terms |
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers/tree/b5c8f996196ba4aa6d8f97e52b5d3b6e70f7e4e2) | Headers and registry at build time | Khronos Group, Apache-2.0 or MIT for vk.xml. Check individual headers |
| Alpine Linux 3.22 aarch64 | Downloaded libraries and headers for guest software rendering | See the 25 package declarations in the Linux inventory |
| PySide6, Qt, PipeWire, zlib, bubblewrap, pasta and iproute2 | Host dependencies, some optional | Installed separately. Check the terms for the installed versions |
| Kotlin and JDK | Local firmware tooling | Check individual tool and runtime licenses |
| [Alpine Linux v3.22](https://dl-cdn.alpinelinux.org/alpine/v3.22/main/aarch64/) | AArch64 musl-dev 1.2.5-r14 and linux-headers 6.14.2-r0, fetched by linux/sysroot | Build inputs only. See musl COPYRIGHT and individual Linux UAPI headers |
| [zlib and MiniZip](https://github.com/openharmony/third_party_zlib/tree/7edd42a1366a6d8dbd26a6c65c00f57dac348511) | Optional guest fallback compiled from pinned source | [zlib license](https://github.com/openharmony/third_party_zlib/blob/7edd42a1366a6d8dbd26a6c65c00f57dac348511/LICENSE), Jean-loup Gailly and Mark Adler. See individual MiniZip notices |

## Android and shared components

| What | Where | Licence |
|---|---|---|
| OpenHarmony: interface headers of the audio driver | `drivers/audio/audio_vdi/` | Apache 2.0, Copyright (c) Huawei Device Co., Ltd. |
| OpenHarmony: declarations of the vibrator driver's interface | `drivers/vibrator/vibrator.cc` | Apache 2.0, Copyright (c) Huawei Device Co., Ltd. |
| OpenHarmony: HUKS, PIN and user authentication drivers. Fetched when building, changed by `chip/msh.patch`; the results are in the app | `chip/` | Apache 2.0 |
| OpenHarmony: HDF's `hdi-gen` and the bounds checking functions, fetched when building; a tool and headers for the row above | `chip/gen.sh` | BSD 3-Clause; Mulan PSL v2 |
| OpenHarmony: how fast the pointer moves (`etc/pointer_motion_acceleration_config.json` of `multimodalinput_input`, commit `765943786`); `MouseDynamic` is changed | `overlay/multimodalinput/` | Apache 2.0, Copyright (c) Huawei Device Co., Ltd. |
| LLVM's libc++ 15.0.7, headers, fetched when building | `chip/fetch.sh` | Apache 2.0 with LLVM exceptions |
| Mesa 27.0.0-devel (Turnip, zink, EGL). Built from a checkout, changed by `drivers/mesa/mesa.patch`; the results are in the app | `drivers/mesa/` | MIT; some files BSD, Boost or CC0: `app/src/main/assets/licenses/mesa.txt` |
| Mesa 26.3.0-devel (PanVK), with the patches of panvk-kbase-android, both fetched when building; the result is in the app | `drivers/mali/` | MIT, Copyright (c) Abhay Byte, XclipseTools and the contributors of panvk-kbase-android; the declarations of Arm's kernel driver in them GPL 2.0 with the syscall note, Copyright (c) ARM Limited: `app/src/main/assets/licenses/mesa.txt` |
| Mesa 27.0.0-devel (`a379b735`) with [soulexit's PanVK patches for Mali-G76 / Kirin 990](https://github.com/soulexit/panvk-kirin990), fetched when building the Job Manager Mali driver (`drivers/mali/kirin.sh`, `build/vulkan.mali.jm.so`); changed by `drivers/mali/kirin990.patch`; the result is in the app | `drivers/mali/` | MIT, Copyright (c) soulexit, Abhay Byte, XclipseTools and the contributors of panvk-kbase-android; some files BSD; declarations of Arm's kernel driver GPL 2.0 with the syscall note, Copyright (c) ARM Limited: `app/src/main/assets/licenses/mesa.txt` |
| Material Symbols, the icons | `app/src/main/res/drawable/` | Apache 2.0, Google |
| The Android robot, changed: the app's icon | `app/src/main/res/drawable/front.xml`, `docs/header.svg`, `docs/social.svg` and `.png` | CC BY 3.0, Google |
| HarmonyOS Sans, the lettering in the header and the preview (outlines; the font itself is not included) | `docs/header.svg`, `docs/social.svg` and `.png` | HarmonyOS Sans Fonts License Agreement, Huawei Device Co., Ltd. |
| Headers of musl, Linux (Adreno's and Mali's drivers among them), Vulkan, GCC's libstdc++, zlib and zstd | `tools/sysroot.sh` | MIT; GPL 2.0 with the syscall note; Apache 2.0; GPL 3.0 with the runtime library exception; Zlib; BSD 3-Clause |
| Jetpack Compose, AndroidX, Kotlin and what they bring | Gradle | Apache 2.0 |
| Shizuku-API 13.1.5 | Gradle | MIT, Copyright (c) 2021 RikkaApps: `app/src/main/assets/licenses/shizuku-api.txt` |
| Gradle Wrapper | `gradle/wrapper/` | Apache 2.0 |

The Linux source tree includes version checks, identifiers and layout information specific to the tested firmware. Keep firmware, extracted or modified libraries, application bytecode, SDK binaries and generated caches out of release archives.
