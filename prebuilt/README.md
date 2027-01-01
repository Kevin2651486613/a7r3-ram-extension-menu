# 随仓库内置预编译插件 (`prebuilt/`)

本目录随仓库直接附带纯原创、零 Sony 固件字节的预编译产物：

| 文件 | 用途 | 大小 | SHA-256 |
| --- | --- | --- | --- |
| `demo_native_tab7_ram.so` | 第 7 大类拓展菜单主插件（4 主页 + 7 原生二级菜单、DISP 同显增强 V2、实时取景 / 相册 5 模式示波器、八向圆形快捷菜单、包围对焦、曝光补偿波轮重映射、双重曝光、扩展长曝、统一 `CONFIG.CFG`、STAPLE 追踪增强、机背屏幕校色、自定义 LUT 与实时浮窗、视频/H.265/4K H.264 4:2:2、机背屏 60fps、5GHz Wi-Fi 与高清图传、14-bit B门、原生 4:3、动态 AED 模型扫描与切换、LA-EA5 增强、像素合并 10MP、后台 FTP 上传，源码入口 [`src/entries/demo_native_tab7.c`](../src/entries/demo_native_tab7.c)） | `1,145,780 bytes` | `65b4e35ddb0ca042257691611b4a5e1ee4b25951c99295f455b1df12407efba9` |
| `a7r3_fl4.ko` | 纯 RAM 4 管线 Ping-Pong ABI v2 内核模块（LUT 色彩管线 + 原位 B 门 14-bit RAW + 原生 4:3 画幅回读回滚 + 视频/H.265/4K 4:2:2 + 视频降噪关闭 + STAPLE 追踪增强 + 拓展长曝 `S2` 拦截，仅运行期生效） | `50,920 bytes` | `2ff6b5a49cf00b630bb09b4a4c32466cb06875a13d902abab440e3637961c565` |
| `a7r3_lut_probe.ko` | Stage 1 只读内核地址/指令指纹校验探针（全点位匹配校验后自动 `rmmod`） | `7,824 bytes` | `e294272203c48df4db0fd8b8636350725b2db7f27209726fccb37a8169ddcd79` |
| `default-18.bin` | 默认 18 组胶片/创意 LUT 风格包（`ZVLOOK01` 格式，来自 `dino2048/ZV-E10-Custom-LUT`，MIT 许可详见 [`LICENSE-default-18-MIT.txt`](LICENSE-default-18-MIT.txt)） | `38,832 bytes` | `10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f` |
| `a7r3-log-rec709.zplook` | 内置 7 组 S-Log2 / S-Log3 / HLG 直出 Rec.709 与胶片还原 LUT 包（`ZPLOOK01` 格式，由 [`tools/cube_to_zplook.py`](../tools/cube_to_zplook.py) 基于真机实测 PP 曲线与 4 级硬件实拍硅片标定生成，GPL-3.0） | `18,256 bytes` | `3a8123155be4db52a06dea03e0f625c84a107ab94feac59ca5c4038ecc3b9eaa` |

## 合规与使用说明

1. **零专有资产**：以上 `.so` 与 `.ko` 均由本仓库基于 GPL-3.0 协议编写的原创 C/汇编源码 freestanding 交叉编译生成，内部**不包含任何** Sony 固件二进制、系统字库或布局资产（水平仪+直方图同显载荷在运行时从用户自己的相机按需提取至 `/tmp_bt/dual_hud_payload.bin`）；`default-18.bin` 仅包含数学 LUT 色彩系数矩阵，依据上游 MIT 协议随目录附带 [`LICENSE-default-18-MIT.txt`](LICENSE-default-18-MIT.txt)。
2. **开箱即用**：普通用户直接双击根目录 `一键注入拓展菜单.bat`（或运行 `python tools/a7r3_addon_console.py one-click`）时，会自动使用 `prebuilt/demo_native_tab7_ram.so` + `prebuilt/a7r3_fl4.ko` + `prebuilt/default-18.bin` 完成纯 RAM 注入与 LUT 加载——**无需联网拉取 `.so`，无需安装 LLVM，也无需手动拷卡**；若只需纯用户态功能，可附加 `--no-lut`。
3. **开发者重新编译**：如修改过 `src/` 源码，运行 `python tools/a7r3_addon_console.py build`（或 `python tools/build_lut_kmod.py`）会生成新的 `build/` 产物；当 `build/` 下存在对应产物时将优先使用本地编译版。
