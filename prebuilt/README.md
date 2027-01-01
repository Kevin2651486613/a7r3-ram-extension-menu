# 随仓库内置预编译插件 (`prebuilt/`)

本目录随仓库直接附带纯原创、零 Sony 固件字节的预编译产物：

| 文件 | 用途 | 大小 | SHA-256 |
| --- | --- | --- | --- |
| `demo_native_tab7_ram.so` | 第 7 大类拓展菜单主插件（基于上游 v3.7.3：4 主页 + 原生二级菜单、DISP 同显增强 V2、实时取景 / 相册 5 模式示波器、八向圆形快捷菜单、包围对焦、曝光补偿波轮重映射、双重曝光、扩展长曝、统一 `CONFIG.CFG`、STAPLE 追踪增强、机背屏幕校色 v2.1、自定义 LUT 与实时浮窗、视频/H.265/4K H.264 4:2:2、机背屏 60fps、5GHz Wi-Fi 与高清图传、14-bit B门、**原生 4:3 / 1:1 / 2.35:1 拓展画幅**、动态 AED 模型扫描与切换、LA-EA5 增强、像素合并 10MP、后台 FTP 上传，源码入口 [`src/entries/demo_native_tab7.c`](../src/entries/demo_native_tab7.c)） | `1,229,172 bytes` | `950421211a617188216647643c0d4b1fe471f6b0d08658d40c68c9e7c78867e5` |
| `a7r3_fl4.ko` | 纯 RAM 4 管线 Ping-Pong ABI v2 内核模块（LUT 色彩管线 + 原位 B 门 14-bit RAW + 原生 `4:3 / 1:1 / 2.35:1` 画幅回读回滚 + 视频/H.265/4K 4:2:2 + 视频降噪关闭 + STAPLE 追踪增强 + 拓展长曝 `S2` 拦截 + AWB 增强 + RAW 旁路，仅运行期生效） | `59,864 bytes` | `85a935d820d6d4e6436c036a3d86a4446d811e41332c75e6fd38ed9c25f9358e` |
| `a7r3_lut_probe.ko` | Stage 1 只读内核地址/指令指纹校验探针（全点位匹配校验后自动 `rmmod`） | `7,820 bytes` | `d5c003cd2627d90862eb03f62b10c65c67f756f5854e1a2a8f52ce36bcb05eb0` |
| `a7r3_aed_boost.ko` | AED 追踪增益内核模块（SD 卡 `A7R3EXT/AED_BST.KO` 按需加载） | `4,288 bytes` | `9c0e70b5983bedd59837901f7aaf97823e468dc241ab99a526b572424e9aa196` |
| `a7r3_laea5_af.ko` | LA-EA5 螺丝刀 A 口 AF 增强内核模块（SD 卡 `A7R3EXT/LAEA5_AF.KO` 按需加载） | `5,200 bytes` | `94e62e88e647b80b383646a26c3c9febfa7e6b28e22535a80ce82f05b26562dd` |
| `default-18.bin` | 默认 18 组胶片/创意 LUT 风格包（`ZVLOOK01` 格式，来自 `dino2048/ZV-E10-Custom-LUT`，MIT 许可详见 [`LICENSE-default-18-MIT.txt`](LICENSE-default-18-MIT.txt)） | `38,832 bytes` | `10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f` |
| `a7r3-log-rec709.zplook` | 内置 7 组 S-Log2 / S-Log3 / HLG 直出 Rec.709 与胶片还原 LUT 包（`ZPLOOK01` 格式，由 [`tools/cube_to_zplook.py`](../tools/cube_to_zplook.py) 基于真机实测 PP 曲线与 4 级硬件实拍硅片标定生成，GPL-3.0） | `18,256 bytes` | `3a8123155be4db52a06dea03e0f625c84a107ab94feac59ca5c4038ecc3b9eaa` |

## 合规与使用说明

1. **零专有资产**：以上 `.so` 与 `.ko` 均由本仓库基于 GPL-3.0 协议编写的原创 C/汇编源码 freestanding 交叉编译生成，内部**不包含任何** Sony 固件二进制、系统字库或布局资产（水平仪+直方图同显载荷在运行时从用户自己的相机按需提取至 `/tmp_bt/dual_hud_payload.bin`）；`default-18.bin` 仅包含数学 LUT 色彩系数矩阵，依据上游 MIT 协议随目录附带 [`LICENSE-default-18-MIT.txt`](LICENSE-default-18-MIT.txt)。
2. **开箱即用**：普通用户直接双击根目录 `一键注入拓展菜单.bat`（或运行 `python tools/a7r3_addon_console.py one-click`）时，会自动使用 `prebuilt/demo_native_tab7_ram.so` + `prebuilt/a7r3_fl4.ko` + `prebuilt/default-18.bin` 完成纯 RAM 注入与 LUT 加载——**无需联网拉取 `.so`，无需安装 LLVM，也无需手动拷卡**；若只需纯用户态功能，可附加 `--no-lut`。
3. **开发者重新编译**：如修改过 `src/` 源码，运行 `python tools/a7r3_addon_console.py build`（或 `python tools/build_lut_kmod.py`）会生成新的 `build/` 产物；当 `build/` 下存在对应产物时将优先使用本地编译版。
