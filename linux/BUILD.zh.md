# 在 Linux 上构建和运行 Droidmony

[English](BUILD.md) · [日本語](README.md) · [致谢与依赖](../THIRD_PARTY.md#linux-x86_64-port) · [许可说明（日文）](LICENSE-AUDIT.md)

将仓库克隆到新目录，在仓库根目录执行以下命令。

## 准备工作

宿主机需要运行 x86_64 Linux，允许普通用户创建用户命名空间，并支持 OverlayFS 和独立挂载的 procfs。我们在 CachyOS 上使用 bubblewrap 0.13.1、Clang/LLD 23、Python 3、PySide6 和 JDK 21 进行了测试。

请安装 Git、Bash、GCC、G++、GNU tar、xz、patch、bubblewrap、LLVM 工具、CMake、Ninja、QEMU 的构建依赖、Kotlin 编译器、glslangValidator 和 curl。如果使用 Gradle 9.4.1 自带的 Kotlin 编译器，请将 `KOTLIN_LIB` 设为 Gradle 的 `lib` 目录。

## 首次运行

请选择以下一种方式，在新克隆的仓库根目录中执行命令。请将示例中的 `/path/to/firmware.zip` 替换为本地固件 ZIP 文件的路径。

默认使用 ARM64 渲染。

```sh
./setup /path/to/firmware.zip
./start
```

如需使用宿主机 CPU 直接渲染，请先安装 Mesa Lavapipe，再执行以下命令。

```sh
./setup --native /path/to/firmware.zip
./start --pc native
```

以后使用 ARM64 渲染时，运行 `./start` 即可打开操作窗口。使用宿主机 CPU 直接渲染时，请运行 `./start --pc native`。

虚拟机默认连接互联网。如需仅使用虚拟局域网，请在启动命令末尾加上 `--local`。操作窗口打开后，在启动按钮上方选择网络模式，然后点击启动按钮。关闭操作窗口后，虚拟机仍会运行。请运行 `linux/stop pc` 关闭虚拟机。

在操作窗口中按 F9 可显示或隐藏启动状态。如需在单独的窗口中查看启动进度、进程状态以及 CPU 和内存使用情况，请在另一个终端运行 `python3 linux/monitor.py` 打开监控窗口。

如果已按默认方式完成安装，之后只需安装 Mesa Lavapipe 并运行 `linux/lavapipe`，即可添加宿主机 CPU 直接渲染支持。

## 手动构建和测试（已运行 setup 则跳过）

`linux/chip` 会下载指定版本的 OpenHarmony 源码和 libc++ 头文件，校验 SHA-256 后使用 `/usr/bin` 下的编译器构建三个虚拟安全芯片驱动。该命令不会覆盖已有的 `build/linux/chip` 目录。如需重新构建，请在新目录中克隆仓库。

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

## 使用本地固件启动

将 `/path/to/local-package.zip` 替换为 MateBook Pro HAD-W24 7.0.0.105 SP10 固件包的路径。请自行承担获取和使用固件的风险，只运行可信的系统镜像。固件压缩包约占 12 GB，解压、构建和保存用户数据还需要额外的磁盘空间。

最后一条命令会使用临时配置启动系统，打开语言选择界面后自动关机。

```sh
set -e
linux/firmware extract /path/to/local-package.zip build/linux/stock
linux/firmware loader build/linux/stock/root build/linux/loader
linux/drivers
linux/software
linux/test --stock build/linux/stock/root --loader build/linux/loader --software --board --audio --network
linux/test-boot --renderer arm64 --timeout 540
```

## 启动与操作

所有渲染方式默认都启用互联网连接。请安装 `ip`、`unshare` 和 `pasta`，并确认 `/dev/net/tun` 可用。虚拟机可以访问宿主机所在的局域网，也可能向外部服务发送设备标识符。

运行 `linux/view --pc arm64 --profile arm-demo`，在启动按钮上方选择网络模式，然后单击启动按钮。添加 `--local` 可将网络限制在虚拟局域网内。添加 `--offline` 会禁用虚拟网卡，此时初始设置可能会停在网络选择界面。

| 快捷键 | 功能 |
| --- | --- |
| F8 | 切换触控和鼠标输入 |
| F9 | 显示或隐藏操作窗口中的启动状态 |
| F12 | 息屏或点亮屏幕 |

如果无法使用 F12，可以展开状态面板并单击“息屏”。要唤醒屏幕，请单击屏幕中央的“点亮屏幕”。

关闭操作窗口后，虚拟机仍会运行。要关闭刚才启动的系统，请执行 `linux/stop arm-demo`。如果使用了其他配置，请将 `arm-demo` 替换为对应的配置名。

## 窗口语言

操作窗口和监控窗口根据宿主机的语言显示简体中文、日语或英语。其他语言默认使用英语。可用 `--lang zh`、`--lang ja` 或 `--lang en` 单独指定窗口语言。例如，运行 `linux/view --lang zh` 或 `python3 linux/monitor.py --lang zh` 可使用简体中文。此设置不会改变 HarmonyOS 的语言。命令行帮助和诊断信息使用英语。

## 使用宿主机 CPU 直接渲染

运行完 `linux/software` 后，在宿主机上安装 Mesa Lavapipe（`libvulkan_lvp.so`）和 `readelf`。虚拟机与宿主进程共享地址空间。请使用可信的镜像和新的测试配置，不要输入个人信息。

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

最后一条命令会打开操作窗口。如果画面显示异常，可运行 `linux/view --pc arm64 --profile arm-demo` 切回 ARM64 渲染。

如需复现 README 中的离线测试，请使用新的配置运行 `linux/view --pc native --local --profile offline-demo --seconds 1800`。在华为账号登录界面依次选择“Create account or reset password”、“Maybe later”和“Don’t use HUAWEI ID”。

## AMD RADV

这是一项实验性功能。运行完 `linux/software` 后，安装 Mesa RADV、pkg-config、Linux UAPI 头文件和 libdrm_amdgpu 开发文件。以下命令会构建适配器并测试启动条件，不会访问 GPU。

```sh
linux/lavapipe --igpu
linux/test-render-licenses --mode igpu
linux/test-igpu-guard
```

请仅使用可信镜像和新的测试配置运行 `linux/view --pc igpu --profile radv-demo`。单击启动按钮后，虚拟机将获得一个渲染节点的访问权限并使用 GPU，可能影响其他使用该 GPU 的应用。此功能尚未在实际硬件上验证。

请关闭 `DM_FAST` 和 `DM_BATCH`。每次启动前，程序都会检查以下三项。

1. 固件解压记录必须标明 `HAD-W24 7.0.0.105`。这条记录无法验证固件真伪或补丁包版本。
2. 宿主机上必须恰好有一个可访问的 Strix Halo 渲染节点（`1002:1586`），使用 amdgpu 和 RADV。
3. DMA-BUF 共享内存和图像布局测试必须通过。临时虚拟机还必须正确渲染 4,096 个像素。

任一检查失败，虚拟机都不会启动。将鼠标悬停在启动按钮上即可查看日志路径。运行 `linux/view --pc arm64 --profile arm-demo` 可切回 CPU 渲染。即使检查通过，驱动仍可能在运行时出现故障。
