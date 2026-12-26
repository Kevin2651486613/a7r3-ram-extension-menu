# macOS 原生一键注入 App（A7R3 一键注入.app）

> **这是一款仅面向 Apple Silicon（arm64）Mac 的图形化一键注入工具，纯 RAM 注入、非固化版（不写相机 Flash / NAND）。**

适用相机：**Sony ILCE-7RM3（α7R III），固件 v3.10**。最低系统：**macOS 12**。

`macos/` 提供一个原生 AppKit 图形界面（源码、图标、`Info.plist` 与 `build_app.sh`），把仓库已有的纯 RAM 部署流程包成桌面 App，当前只构建 / 签名并实测了 **Apple Silicon（arm64）**。
它是 **USB 纯 RAM 一键注入**，**不是 SD 卡固化入口**，不写相机 Flash / NAND；重启相机或断电后注入内容即清空，原厂菜单恢复。

> [!CAUTION]
> 本项目会通过 USB Service Mode 与运行中的相机进程交互。开始前请完整阅读 [DISCLAIMER.md](../DISCLAIMER.md) 与 [CONTRIBUTING.md](../CONTRIBUTING.md)；风险自担，只在 ILCE-7RM3 固件 v3.10 的测试场景使用。

## 验证记录

2026-12-26 由 **Hxxx** 在真机上测试通过：

| 项目 | 结果 |
| --- | --- |
| 相机 / 固件 | ILCE-7RM3，v3.10 |
| 主机 | Apple Silicon（arm64），macOS 15.8.4 |
| 流程 | 一条龙：Mass Storage（054c:0bff）→ 一次管理员授权 → Service Mode（054c:0336）→ 普通用户部署 |
| 部署结果 | 控制台 19 项 `[OK]`，最终显示「✓ 部署完成」；相机 `MENU` 出现第 7 大类「拓展菜单」 |
| 构建 | 干净上游源码 full profile（25/25 功能）；App 本地 ad-hoc 签名并通过 `codesign --verify --deep --strict` |
| 界面自检 | 无相机状态、刷新、白色 / 黑色 / 跟随系统三种外观及持久化、打开日志 |

**尚未覆盖**：Intel Mac；macOS 12–14；SIP 启用环境；其他机型或固件。

测试机的 `csrutil status` 为 **disabled**，所以「真机成功」不是 SIP 启用环境下的实测结果。实现本身只使用用户态 IOKit 与 libusb（见下文「权限与 SIP」），不依赖关闭 SIP；欢迎在 SIP 启用环境验证后反馈。

## 使用

已经拿到构建好的 `A7R3 一键注入.app` 时：

1. 相机设置 `MENU → 设置（黄箱子）→ USB连接` 为 **大容量存储（Mass Storage）**，用可靠的数据线直连 Mac 并开机（不要在注入时休眠）。
2. 双击打开 **`A7R3 一键注入.app`**。App 会自动检测 USB 状态（每 4 秒刷新，也可点「刷新状态」）。
   - 未连接：「未检测到相机」，「一键注入」不可用。
   - 已连接：显示 `已连接 · Mass Storage（054c:0bff）` 或 `已连接 · Service Mode（054c:0336）`，此时可以注入。
3. 点 **「一键注入（纯 RAM）」**。
   - 从 Mass Storage 开始时，会弹出**一次** macOS 管理员授权对话框，输入登录密码后 `switch_senser` 把相机切到 Service Mode。
   - 若相机已经在 Service Mode，直接部署，**不弹管理员授权**。
   - 之后状态变成「正在写入相机 RAM…」；请不要关闭相机、拔线、退出 App 或让电脑休眠。
4. 出现 `✓ 注入完成！按相机 MENU → 顶栏第 7 大类「拓展菜单」。` 后，即可在相机上按 `MENU` 使用。
5. 使用完毕：点 **「安全卸载」**，等待「已安全卸载并恢复原生钩子」提示；随后重启相机即可退出 Service Mode、回到正常模式。也可以直接关闭相机电源：RAM 内容清空，原厂菜单恢复。

### 界面控件

| 控件 | 作用 |
| --- | --- |
| 一键注入（纯 RAM） | 完整执行「切换 Service Mode（必要时）→ 纯 RAM 部署」。与 CLI 的 `deploy` 相同，包含 LUT 模块与内置 default-18 风格包。 |
| 刷新状态 | 立即重新执行只读 USB 检测。 |
| 安全卸载 | 仅在 Service Mode 可用：调用 `a7r3_addon_console.py quit` 还原全部原生钩子。当前没有运行中的实例时会提示无需卸载。 |
| 打开日志 | 用默认应用打开本次日志文件。 |
| 外观：白色 / 黑色 / 跟随系统 | 右上角三段选择；默认「跟随系统」，选择会保存到本机 `NSUserDefaults`（`com.hxxx.a7r3-injector`），重启 App 后保留。 |

日志在 **`~/Library/Logs/A7R3Injector/last-run.log`**；每次启动 App 会重写该文件。界面下方同时实时显示控制台输出。

**管理员授权只用于第一阶段**：由 `switch_senser` 抓取 0bff 相机的 USB 控制权并发送切换请求（中途失败会释放抓取、重枚举回 Mass Storage）；如果本机 sudo 凭据仍在缓存期，会先静默尝试 `sudo -n`，可用时连这一次弹框也省掉。

## 权限与 SIP

- **不要求关闭 SIP**。没有安装 kext、没有写 `/System`、没有 `csrutil` 操作、没有 launchd / 登录项 / 后台守护。`switch_senser` 只调用用户态 IOKit USBLib（`USBDeviceOpenSeize`、`USBDeviceReEnumerate`、`DeviceRequestTO` 等）与相机的 USB 协议交互，只需要这一次管理员权限。
- 第二阶段（写入相机 RAM）是**普通用户权限**：App 用 Python + libusb 运行仓库自带的 `tools/a7r3_addon_console.py deploy`。
- App 不申请辅助功能、屏幕录制、输入监控、完全磁盘访问；部署路径不需要联网（`.so`、LUT 包、双显缓存都已带入 bundle）。
- 仍需系统里已有 **Python 3.10+**（App 打包的是 Python 依赖，不含解释器）。优先找 `A7R3_PYTHON`，其次 python.org 的 `/Library/Frameworks/Python.framework/Versions/3.14…3.10`、Homebrew 路径等。
- 相机进入 Service Mode 后，重启相机或拔线重连即可回到正常 USB 模式；再次使用时重新注入即可。

## 构建（开发者）

普通使用者拿到 App 后不需要执行本节，也不需要 LLVM / pip。

`macos/build_app.sh` 的前置条件：

- macOS 12+ 与 Xcode Command Line Tools（`clang`、`swiftc`、`iconutil`、`sips`、`codesign`）。
- Python 3.10+，并且所选解释器能导入 `usb`（pyusb）、`Cryptodome`（pycryptodomex）、`keystone`（keystone-engine）；可用 `pip install -r requirements.txt`，或把 `PYTHONPATH` / `A7R3_DEPS_DIR` 指向它们所在的公共父目录。`keystone/libkeystone.dylib` 必须存在。
- `libusb-1.0.0.dylib`。脚本自动探测 Homebrew / MacPorts 常见路径；也可用 `A7R3_LIBUSB_PATH` 指定（支持 `~`）。
- 仓库 `build/` 中已有 `demo_native_tab7_ram.so`、`dual_hud_payload.bin`、`dual_hud_v2_payload.bin`，以及 `prebuilt/a7r3_fl4.ko`、`prebuilt/default-18.bin`。先按 [README 方式二](../README.md#方式二开发者--从源码编译windows--macos--linux) 准备 `.so`；如果本地有编译器但还没生成两个双显缓存：

  ```bash
  # 只读获取 viewStlrec.uxc 并生成 dual_hud_payload.bin 与 dual_hud_v2_payload.bin
  python3 tools/gen_dual_hud_payload.py --from-camera
  ```

  也可以把仓库内置的 `prebuilt/demo_native_tab7_ram.so` 复制为 `build/demo_native_tab7_ram.so` 后使用（App 统一走 `build/` 优先的部署路径）。

路径相关的变量可写入被 `.gitignore` 忽略的 `.env.local`（模板见 `.env.example`），`build_app.sh` 会自动加载；不要把 `.env.local`、固件库或含个人路径的文件提进仓库。

```bash
# 1. 可选：干净的独立 Python 环境装运行依赖
python3 -m pip install -r requirements.txt
# 如需自己交叉编译 .so：brew install llvm libusb

# 2. 打包 App；不传输出目录时写到仓库上一级目录
./macos/build_app.sh
# 也可以指定输出目录： ./macos/build_app.sh ~/Applications
```

产物是 `A7R3 一键注入.app`（约 19 MB）。`build_app.sh` 会：编译 `tools/macos/switch_senser.c`；编译 `macos/main.swift` + `macos/AppDelegate.swift`；用 `macos/AppIcon.png` 经 `sips` / `iconutil` 生成 `AppIcon.icns`；把仓库（排除 `.git` / `.env.local` / `__pycache__`）和三个 Python 依赖、libusb 动态库一起打包；清理权限、ad-hoc 签名并做 `codesign --verify --deep --strict`；最后用新构建的 App 替换旧 App。

App 运行时只用到 `Contents/Resources/repo`、`deps/python`、`deps/lib/libusb-1.0.0.dylib`、`bin/switch_senser`；不需要 LLVM 或 Sony 固件库。当前是**本地 ad-hoc 签名**，没有 Developer ID / 公证；跨机器分发时请自行处理 Gatekeeper。

### 重新生成图标（可选）

`macos/AppIcon.png` 已随源码提交，构建时不需要额外依赖。只有想调整图标才需要 Pillow + numpy 运行 `python3 macos/make_icon.py macos/AppIcon.png`（Pillow 仅用于生成图标，不是 App 或构建脚本的依赖）。

## 本次移植改了什么

| 文件 | 内容 |
| --- | --- |
| `macos/main.swift`, `macos/AppDelegate.swift` | 原生 AppKit 窗口、相机状态检测、一键注入、安全卸载、实时日志、外观切换（白色 / 黑色 / 跟随系统）。 |
| `macos/Info.plist`, `macos/AppIcon.png`, `macos/make_icon.py` | App 元数据与图标；`make_icon.py` 只是图标生成器，不参与构建必需流程。 |
| `macos/build_app.sh` | 一键构建 / 打包 / ad-hoc 签名脚本。 |
| `tools/macos/switch_senser.c` | macOS 用户态切换助手：IOKit 抓取 USB 设备 → Bulk-Only MSC INQUIRY → 厂商 `start_senser` 请求 → Senser 协议三轮认证（cmd 1/3/5）→ 轮询到 054c:0336。`--dry` 仅做只读检测。 |
| `tools/env_config.py` | `.env.local` 的 `~` 展开，允许用户相对家目录写路径。 |
| `tools/vendor/pmca/usb/driver/generic/libusb.py` | 支持 `A7R3_LIBUSB_PATH` 指向非 Homebrew 的 libusb；忽略 macOS 15 DriverKit 的 detach `EACCES`。 |
| `tools/ram_loader/build_ram_tools.py`, `tools/build_addon.py` | LLVM 探测兼容 `~/.local/opt/llvm/bin` 与 `LLVM-*`；clang ≥ 19 使用 `--ld-path=`；clang ≥ 20 关闭新增警告。 |
| `tools/deploy_ram.py` | libusb 后端选择；>320 KiB 文件分段上传再在 `/tmp_bt` 合并；`/tmp_bt` 必须为 tmpfs 才继续；写入前只读校验 4 个 v3.10 锚点；保持相机唤醒的 keepalive；macOS 切换提示指向 App / `switch_senser`。 |
| `tools/a7r3_addon_console.py` | `check` 兼容 `A7R3_LIBUSB_PATH`；`open` / `quit` 前确保 `/tmp_bt` 挂载为 tmpfs；不搬入任何下游私有功能模块。 |

本次没有搬入下游私有功能（如焦点颜色、快门音效嵌入、LUT 按键等）；`features_manifest.json` 的 `full` profile 仍是上游的 25 项。纯 RAM、fail-closed 检查、明文哈希校验与既有钩子还原逻辑不改。

## 故障排查

| 现象 | 处理 |
| --- | --- |
| 一直「未检测到相机」 | 确认用数据线直连、相机开机；USB 模式为 Mass Storage 或 Service Mode；重新插拔后点「刷新状态」；退出可能占用相机的软件（如 Imaging Edge）。 |
| 从 Mass Storage 切换失败 / 提示 exclusive access | 关闭占用相机的软件，重新插拔相机再点一次「一键注入」；确认没有别的进程在访问 054c:0bff。 |
| 切换成功后部署报错 | 看日志与界面提示；多数情况相机会留在 Service Mode，可点「刷新状态」后再次点「一键注入」重试，或断电重启相机后重来。 |
| 弹出管理员授权时点了取消 | 不会切换；可直接再次点「一键注入」。 |
| 安全卸载后相机界面仍像 Service Mode | 这是正常现象：重启相机回到正常模式。 |
| App 打开时报错 / 无反应 | 确认系统已有 Python 3.10+；在终端运行 `open -W 'A7R3 一键注入.app'` 看错误，或查看 `~/Library/Logs/A7R3Injector/last-run.log`。 |

更多通用问题见 [README 常见问题与排查](../README.md#常见问题与排查)；纯内存与挂钩安全规则见 [CONTRIBUTING.md](../CONTRIBUTING.md) 与 [DISCLAIMER.md](../DISCLAIMER.md)。
