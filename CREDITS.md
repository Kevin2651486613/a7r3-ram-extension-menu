# 引用工程与致谢 / CREDITS & ACKNOWLEDGEMENTS

本仓库的原创 C SDK、纯内存挂钩模块、自动化工具链与技术文档均以 **[GPL-3.0 协议](LICENSE)** 开源（本次协议变更前的历史发布版本仍按 MIT 提供）；仓库中**不包含**任何 Sony 原厂固件二进制文件、专有字库，也未在主线源码中混入非兼容商用限制协议的代码。

以下完整列出本项目使用、集成或参考的外部工程、工具链与公开逆向研究。

---

## 1. 随仓库附带的第三方组件

| 组件 | 上游项目 / 作者 | 协议 | 说明 |
| --- | --- | --- | --- |
| `tools/vendor/pmca/` | [ma1co/Sony-PMCA-RE](https://github.com/ma1co/Sony-PMCA-RE) (`ma1co`) | **MIT** | 按最小闭包精简内置的 USB Service Mode 握手、Senser 终端与 `/tmp_bt` 文件读写子集（去除 APK/商店/固件/TLS 等无关模块）；详见 [tools/vendor/pmca/README.md](tools/vendor/pmca/README.md) 与 [LICENSE-MIT.txt](tools/vendor/pmca/LICENSE-MIT.txt) |
| `tools/win_driver/wdi-simple.exe` | [pbatard/libwdi](https://github.com/pbatard/libwdi) (`v1.5.1`) & [mcuee/libusb-win32](https://github.com/mcuee/libusb-win32) (`v1.4.0.0`) | **LGPL-3.0** / **GPL-3.0** | Windows 端独立子进程命令行工具，用于为相连 Sony 相机临时安装 `libusb0` 并在注入完成后通过 `pnputil` 卸载还原；详见 [tools/win_driver/README.md](tools/win_driver/README.md) 与 [LICENSE-LGPL-3.0.txt](tools/win_driver/LICENSE-LGPL-3.0.txt) |
| `prebuilt/default-18.bin` | `dino2048/ZV-E10-Custom-LUT` (`dino2048`) | **MIT** | 内置 18 组默认 `ZVLOOK01` 胶片/风格色彩包（仅含公开数学 LUT 参数），保留上游 MIT 许可声明于 [prebuilt/LICENSE-default-18-MIT.txt](prebuilt/LICENSE-default-18-MIT.txt) |
| `src/core/a7r3_latin4_font.h` | [adobe-fonts/source-sans](https://github.com/adobe-fonts/source-sans) (**Adobe Source Sans Pro**, Paul D. Hunt / Adobe) | **SIL Open Font License 1.1 (OFL-1.1)** | 仅随仓库分发经 `tools/gen_latin4_atlas.py`（FreeType 2.13.3）光栅化并打包的 4-bit 英文/ASCII 点阵图集（`Regular` / `Semibold` / `Bold`，`U+0020`–`U+007E` + `U+00B1`）；原始 `.otf` 字体文件**不**随仓库分发；遵循 SIL OFL 1.1 保留作者归属与许可说明（不含 Reserved Font Name 冲突，独立于主工程源码协议，不将其作为源码重授权） |

---

## 2. 构建与运行时外部依赖（`pip` / 系统工具）

| 组件 | 上游项目 / 组织 | 协议 | 用途 |
| --- | --- | --- | --- |
| **LLVM / Clang + LLD** | [llvm/llvm-project](https://github.com/llvm/llvm-project) | Apache-2.0 with LLVM-exception | 交叉编译 ARMv7-A freestanding `.so` 与 ELF 校验（`clang` / `ld.lld` / `llvm-readelf`；使用预编译 Release `.so` 时不需要） |
| **Keystone Engine** | [keystone-engine/keystone](https://github.com/keystone-engine/keystone) | GPLv2 | 宿主机端汇编远程 ARM ELF 工具（`tools/ram_loader/` 自身为清洁室实现；Keystone 仅为 pip 运行时依赖，不随仓库分发，故其 GPLv2 与本仓库 GPL-3.0 不构成组合分发冲突） |
| **PyUSB / libusb** | [pyusb/pyusb](https://github.com/pyusb/pyusb) & [libusb/libusb](https://github.com/libusb/libusb) | BSD-3-Clause / LGPL-2.1 | 跨平台 USB 底层读写接口 |
| **Termux / Termux:API** | [termux/termux-api](https://github.com/termux/termux-api) & [termux/termux-packages](https://github.com/termux/termux-packages) | **GPL-3.0**（termux-api）；其余各包按上游协议 | `mobile/` 手机方案在 Android 上的运行环境，提供 `termux-usb` 文件描述符桥接；不随仓库分发，由用户从 Termux 软件源安装 |
| **python-libusb1** | [vpelletier/python-libusb1](https://github.com/vpelletier/python-libusb1) | **LGPL-2.1** | `mobile/` 手机方案中把 `termux-usb` 传入的 fd 包装为 libusb 句柄（`libusb_wrap_sys_device`）；不随仓库分发 |
| **PyCryptodomex** | [Legrandin/pycryptodome](https://github.com/Legrandin/pycryptodome) | BSD-2-Clause / Public Domain | Senser 认证握手所需的 SHA-256 哈希计算 |
| **FFmpeg**（可选） | [FFmpeg](https://ffmpeg.org/) | LGPL / GPL | 将外部音频转换为机内兼容的 24 kHz 单声道 16-bit PCM `.wav` |
| **Pillow**（可选） | [python-pillow/Pillow](https://github.com/python-pillow/Pillow) | HPND | 仅用于重新生成实时 LUT / 屏幕校色侧边浮窗的 CJK 4-bit 字模头文件（`tools/gen_lut_view_font.py` / `tools/gen_dcal_font.py`，预生成头文件已随仓库提交）或已归档的 `src/legacy/` MD3 字模，日常编译与使用不需要 |

> 注：纯 RAM 注入所需的 [terminal_shell.py](tools/ram_loader/terminal_shell.py)、[build_mem_writer.py](tools/ram_loader/build_mem_writer.py)、[build_show_hex.py](tools/ram_loader/build_show_hex.py) 与 [build_ram_tools.py](tools/ram_loader/build_ram_tools.py) 均采用清洁室方式从零实现（随仓库主体以 GPL-3.0 授权），仅调用内置精简版 `tools/vendor/pmca/` 的终端收发接口与 Linux 标准系统调用。

> 注：`mobile/` 手机方案**不依赖 Keystone** —— aarch64 的 Termux 暂无可用轮子，[mobile/termux/keystone.py](mobile/termux/keystone.py) 把同一调用接口转发给 Termux 软件源的 `llvm-mc` / `ld.lld` / `llvm-objcopy`，因此复用上表中的 LLVM 依赖即可，且输出与真 keystone 逐字节一致（[mobile/termux/selftest.py](mobile/termux/selftest.py) 可验证）。

---

## 3. 公开逆向研究与引用工程致谢

本项目的实现思路、固件互操作偏移方法论及纯内存调试经验参考了以下优秀的开源项目与社区研究（均以**思路参考与清洁室互操作研究**方式借鉴，未直接拷贝其代码或专有资产）：

| 项目 / 研究 | 作者 / 维护者 | 参考方向与致谢内容 |
| --- | --- | --- |
| [ma1co/Sony-PMCA-RE](https://github.com/ma1co/Sony-PMCA-RE) | ma1co | Sony USB Service Mode / Senser 通信协议、固件解包与 `fwtool.py` 先行研究 |
| `ZV-E10-Custom-LUT` (`MIT`) | dino2048 | BIONZ X 4 管线自定义 LUT 架构、`ZVLOOK01` 二进制包格式与 `0x7E57..0x7E5E` 控制 ABI 设计参考（本仓库为 A7R3 v3.10 纯 RAM 适配重写实现） |
| [nolan2628/ZVE10-Plugin](https://github.com/nolan2628/ZVE10-Plugin) | nolan2628 | `ZPLOOK01`（`.zplook`）多风格滤镜包格式（最多 64 组 LUT）、高光/阴影微调、10%～200% 强度、矩阵连乘保护与单色保护思路参考（本仓库为 A7R3 v3.10 双 Bank ABI v2 纯内存清洁室适配重写实现，未拷贝其代码，亦未随仓库分发其风格包） |
| [Bigrabbit057/sony-a7r3-creative-studio](https://github.com/Bigrabbit057/sony-a7r3-creative-studio) | Bigrabbit057 | A7R3 双显 HUD 布局思路、显存结构、Service Mode 交互与固件研究（上游为 GPLv3；本仓库相关钩子与 `gen_dual_hud_payload.py` 均为清洁室原创实现，未复用其代码） |
| [PCIEARIA/A6400-Extra-Menu](https://github.com/PCIEARIA/A6400-Extra-Menu) | PCIEARIA | CXD90045 同代机身功能架构与体验参考，包含 VPH 3×3 CCM 机背屏校色方向、UI 60fps 帧步长与列表滚动加速思路、实时 LUT 浮窗交互对比（本仓库 A7R3 v3.10 实现均基于实机逆向偏移与纯 GOT / 纯内存清洁室重写，不复用 `.text` 补丁方案） |
| [waisiwei17/sony-a7c-open-plugin](https://github.com/waisiwei17/sony-a7c-open-plugin) (`PolyForm NC 1.0.0`) | waisiwei17 | `experimental/gallery_touch_fw200/scale.h` 与 `pinch.h` 回放双指缩放架构思路参考：保留原厂 `0x102` 模式以维持 `reference` 像素基准与 60fps 原生单指拖动、在渲染/效果层 18 字节 `zoom_scale` 记录处仅改写 `index`/`current`/`first`/`saved` 并按 `1.1^index` 对齐波轮档位、以及按指间距离等比缩放（`base * span / gap`）公式（本仓库 A7R3 v3.10 `libObj+0x14bfb8` 钩子与 `a7r3_gesture.c` 均为清洁室原创重写实现，未拷贝任何上游代码） |
| [ivica00/bionz-x-research](https://github.com/ivica00/bionz-x-research) | ivica00 | BIONZ X / CXD90045 视频编码管线、`Imola` HEVC/AVC 参数表结构与前端 8-bit YC 硬件限制研究参考 |
| [Derek2011cc/A7M3-Firmware-QEMU-Boot-Experiment](https://github.com/Derek2011cc/A7M3-Firmware-QEMU-Boot-Experiment) / [a7m3-QEMU-shell](https://github.com/Derek2011cc/a7m3-QEMU-shell) / [a7m3-connect-shell](https://github.com/Derek2011cc/a7m3-connect-shell) | Derek2011cc | Sony ARM 固件 QEMU 仿真环境、2D 光栅与真机 Shell 连接/内存注入方法论 |
| [chocotan/a7c2-qemu](https://github.com/chocotan/a7c2-qemu) / [a7m3-qemu](https://github.com/chocotan/a7m3-qemu) / [zve10-qemu](https://github.com/chocotan/zve10-qemu) | chocotan | Sony 相机 QEMU 调试、原生菜单设置树与 OSD 渲染探索经验 |
| [robinshie/Sony_A7M3](https://github.com/robinshie/Sony_A7M3) | robin code | Sony 机身分区结构、文件系统与固件符号整理 |
| *ILCE-7M4-RE* / *Sony-ILCE-7M4-Linux* | DavidBuchanan314 | Sony Alpha 平台逆向分析与 Linux/ARM 工具链研究 |
| *CXD90045-FPSU* | Lost-week-1025 | CXD90045 SoC 平台与底层硬件资料参考 |
| *a7c2-service-preload* | YuuLuo | Service Mode 与进程内动态预加载先行探索 |

### 社区 PR 贡献致谢

- **`YN-error`**：提交上游 PR #5（修复屏蔽 EV 拨盘时伪造 `0,0` 事件导致的菜单连跳两行与意外退回取景问题）；
- **`JamesJiang97`（Jiang Zhongqing）**：提交上游 PR #6 / #7（修复 Clang 12+ `--ld-path=` 链接参数与缺少 `libkeystone` 原生库时的离线检测提示）；
- **`cautious233`**：提交 PR #19（macOS USB 抓包桥接工具 `tools/macos/`）；
- **`Hxxx8873`**：提交 PR #28（macOS 原生 Apple Silicon 图形化一键注入 App v2.5.0 `macos/`）；
- **`W3141592`**：提交 PR #30（`display_cal v2.1` Gamma LUT + 15 轴机背屏校色）；
- **`xiaojian94xiaojian`（J lin）**：提交 PR #33（拍照模式视觉自动抓拍：雷电/烟花 + 运动检测 beta）；
- **`HumamKhelili`**：提交 PR #34（单二进制运行时中英文切换 + 共享 4-bit Latin 矢量字库，取代 PR #17）。

向以上所有作者、PR 贡献者与 Sony 开源逆向社区致以诚挚感谢。

---

## 4. 商标与免责声明

- Sony、α / Alpha、ILCE-7RM3、α7R III 等均为 Sony Group Corporation 的注册商标，本项目与其无任何官方从属或授权关系。
- 使用与风险责任请完整阅读 **[DISCLAIMER.md](DISCLAIMER.md)**。
