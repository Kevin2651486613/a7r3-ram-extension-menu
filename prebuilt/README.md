# 随仓库内置预编译插件 (`prebuilt/`)

本目录随仓库直接附带纯原创、零 Sony 固件字节的预编译产物：

| 文件 | 用途 | 大小 | SHA-256 |
| --- | --- | --- | --- |
| `demo_native_tab7_ram.so` | 第 7 大类拓展菜单主插件（含 Tab 7 Page 3 LUT 控制界面，源码入口 [`src/entries/demo_native_tab7.c`](../src/entries/demo_native_tab7.c)） | `160,180 bytes` | `813936da465c60397cfed96131be63356f843b7847d028474bc81f01c5571354` |
| `a7r3_fl4.ko` | 纯 RAM 4 管线自定义 LUT 内核模块（挂载于 `av-cam.bin` 色彩矩阵/系数/3D 网格/Gamma 管线，仅运行期生效） | `17,408 bytes` | `aed986988b4fd487b8b9fd8af18e6c48c2698dce420d9b6f07c700f4c48ab4d6` |
| `a7r3_lut_probe.ko` | Stage 1 只读内核地址/指令指纹校验探针（验证 6/6 点位匹配后自动 `rmmod`） | `3,856 bytes` | `5b1e86873c28c1be5c9f8bdb2e87dcfa4bb13c8a154fd27627473921cd49fdff` |
| `default-18.bin` | 默认 18 组胶片/创意 LUT 风格包（`ZVLOOK01` 格式，来自 `dino2048/ZV-E10-Custom-LUT`，MIT 许可详见 [`LICENSE-default-18-MIT.txt`](LICENSE-default-18-MIT.txt)） | `38,832 bytes` | `10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f` |
| `a7r3_loader_preload.so` | 固化入口通用加载器 **v1.2**（零 `DT_NEEDED`，`2 MiB` 匿名 `mmap` 临时缓冲，`/tmp_bt` 预挂 1 MiB 自动 `MS_REMOUNT` 扩至 `16M`，日志写入 `SDK_LDR_VER=v1.2`，源码 [`src/loader/a7r3_flash_loader.c`](../src/loader/a7r3_flash_loader.c)） | `14,048 bytes` | `19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d` |

### 固化注入器版本历史

| 版本 | 大小 | SHA-256 | 说明 |
| --- | --- | --- | --- |
| `v1.0` | `13,776 bytes` | `bdc0cf60...` | 初版通用加载器（2 MiB 临时 `mmap`、原子 CAS、「一键注入」纯内存改名） |
| `v1.1` | `13,956 bytes` | `c4f95587cef16f4be94d9a0697ce59750759b974026b6dc1d095e95ea30f34df` | 修复预挂 1 MiB `/tmp_bt` `tmpfs` 自动 `MS_REMOUNT` 扩至 `16M` |
| `v1.2` | `14,048 bytes` | `19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d` | **最新**：新增 `A7R3_LOADER_VERSION` 宏与 `SDK_LDR_VER=v1.2` 日志/二进制版本标记 |

## 合规与使用说明

1. **零专有资产**：以上 `.so` 与 `.ko` 均由本仓库基于 GPL-3.0 协议编写的原创 C/汇编源码 freestanding 交叉编译生成，内部**不包含任何** Sony 固件二进制、系统字库或布局资产（水平仪+直方图同显载荷在运行时从用户自己的相机按需提取至 `/tmp_bt/dual_hud_payload.bin`）；`default-18.bin` 仅包含数学 LUT 色彩系数矩阵，依据上游 MIT 协议随目录附带 [`LICENSE-default-18-MIT.txt`](LICENSE-default-18-MIT.txt)。
2. **开箱即用**：普通用户直接双击根目录 `一键注入拓展菜单.bat`（或运行 `python tools/a7r3_addon_console.py one-click`）时，会自动使用 `prebuilt/demo_native_tab7_ram.so` + `prebuilt/a7r3_fl4.ko` + `prebuilt/default-18.bin` 完成纯 RAM 注入与 LUT 加载——**无需联网拉取 `.so`，无需安装 LLVM，也无需手动拷卡**；若只需纯用户态功能，可附加 `--no-lut`。
3. **开发者重新编译**：如修改过 `src/` 源码，运行 `python tools/a7r3_addon_console.py build`（或 `python tools/build_lut_kmod.py`）会生成新的 `build/` 产物；当 `build/` 下存在对应产物时将优先使用本地编译版。
