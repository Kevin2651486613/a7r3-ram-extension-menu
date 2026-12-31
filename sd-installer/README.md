# A7R3 一键固化器 · A7R3-SD-Installer

[![Target](https://img.shields.io/badge/Target-ILCE--7RM3%20v3.10-blue.svg)]()
[![Platform](https://img.shields.io/badge/Platform-Windows%2010%2F11%20x64-0078D6.svg)]()
[![Version](https://img.shields.io/badge/Version-v0.4.2-brightgreen.svg)](docs/releases/v0.4.2.md)
[![License](https://img.shields.io/badge/License-GPL--3.0-blue.svg)](../../LICENSE)

适用于 **Sony ILCE-7RM3（α7R III，固件 v3.10）** 的 Windows 桌面封装：把上游拓展菜单的 SD 卡资源部署做成「选卡 → 一键写入 → 备份 / 校验 / 回滚」的可视化流程，并整合上游桌面端的相机工具、LUT 工坊与内容工具。

> [!CAUTION]
> 本项目是社区开源封装，**不是 Sony 或上游作者的官方发布物**。SD 卡写入不触碰相机闪存；但「相机入口 → 固化安装 / 回滚」属高风险操作，只支持 ILCE-7RM3 v3.10，使用前请阅读 [安全边界](#安全边界必读) 与上游 [DISCLAIMER.md](../../DISCLAIMER.md)。

![主页](docs/screenshots/home_ready.png)

## 特性

- **SD 卡一键固化**：自动枚举可移动卷，严格排除系统盘与只读卷；只管理 `A7R3EXT/` 与 2 个内置 LUT 文件名，不格式化卡、不删照片、不覆盖 `CONFIG.CFG` 等用户数据。
- **事务式写入与回滚**：校验 `payload_manifest.json` 与源文件 SHA-256；写前备份、逐文件临时文件 + `fsync` + `os.replace`、写后逐个与整包校验，失败自动回退；备份在 `%LOCALAPPDATA%\A7R3SDTool\backups\<id>\`，回滚前预检冲突，中断可续跑。
- **相机入口固化安装 / 升级 / 一键回滚**（高风险，需双重授权）：复用上游 `install_persistent_entry.py` 与官方桌面 sidecar，管理员 UAC 自提升，界面完成风险确认 + 指定确认词后才会把 `approved_flash` 传给工作器，不会自动执行。
- **固化入口加载器 v1.2**：v0.4.2 内置并自动升级机内加载器，加载前把 1 MiB `/tmp_bt` 扩到 16M，修复 v3.6.x 插件「一键注入」没反应（日志带 `SDK_LDR_VER=v1.2`）。
- **内存注入插件默认最新**：随包内置上游最新稳定版，联网自动更新到最新稳定 Release（离线沿用上次联网版本），自动识别上游改名后的资产；只写应用私有副本，仍需用户在「一键固化」页写卡后才生效。
- **LUT 工坊**：在线浏览 LUT 仓库（搜索 / 色彩空间 / 标签 / 排序 / 翻页），下载后自动跳到写入页；也可拖拽 `.cube` 转成 A7R3 风格包（单包最多 64 个 look）并写入存储卡，支持备份与回滚。
- **相机工具与内容工坊**：一键真机注入（环境检查 / 检测相机 / 状态查询 / 演示流程 / 恢复驱动 / 卸载插件）、环境与相机 / 滤镜状态诊断、快门音效转换、USB3 PC Remote 照片接收、内置 FTP 接收服务器、SD 卡文件夹工具。
- **软件自更新**：读取官网 `update.json` 检查版本，下载并校验 SHA-256 后询问是否运行新 EXE，不静默覆盖旧版本。
- **自动错误上报（可关闭）**：采集错误 / traceback / 最近日志与电脑、相机上下文，自动脱敏、指纹去重、离线队列重试；可在「资源包」页关闭。开源仓库源码**不内置上报密钥**，需通过环境变量 `A7R3_ERROR_REPORT_INGEST_KEY` 注入，未配置时自动关闭。

## 下载

| 项目 | 内容 |
| --- | --- |
| 当前版本 | **v0.4.2**（2026-12-31）· [发布说明](docs/releases/v0.4.2.md) · [全部版本](#版本历史) |
| 官网下载 | <https://a7r3-sd-installer.app.workbuddy.host/> |
| GitHub Release | 主仓库 [TuTaciiefn/A7R3-SD-Installer Releases](https://github.com/TuTaciiefn/A7R3-SD-Installer/releases) — 每个版本（v0.1.0 → v0.4.2）的发布说明；v0.4.2 附 `A7R3-SD-Installer-v0.4.2.zip`，v0.4.1 附历史 EXE（仅作归档，建议使用 v0.4.2） |
| 下载包内容 | `A7R3-SD-Installer.exe` + `使用说明.md`（ZIP 2 个条目，74,066,612 字节） |
| EXE SHA-256 | `774ca56860e0edf68a04fa16cada42447f98c2378c89e7654292229b1783a90e`（74,597,154 字节） |
| ZIP SHA-256 | `8aa4ca11cfdc84646882d6f83d59b58b9b790604a545d8fcc5c6d211ccffc8f2` |
| 系统要求 | Windows 10/11 x64；发布 EXE 不需要 Python；源码构建需 Python 3.13 |
| 相机 | Sony ILCE-7RM3（α7R III），固件 v3.10 |

> EXE 未签名，SmartScreen 可能提示未知发布者；请用上表 SHA-256 校验下载物。

## 截图

| 一键固化 | 资源包（内存注入插件版本 / 自动更新） |
| --- | --- |
| ![主页](docs/screenshots/home_ready.png) | ![资源包](docs/screenshots/resources.png) |
| **相机入口** | **备份与回滚** |
| ![相机入口](docs/screenshots/camera.png) | ![备份与回滚](docs/screenshots/backups_filled.png) |
| **LUT 工坊** | **在线 LUT 仓库** |
| ![LUT 工坊](docs/screenshots/lut.png) | ![在线 LUT](docs/screenshots/lut_online.png) |
| **相机工具（一键真机注入）** | **状态诊断** |
| ![真机注入](docs/screenshots/desktop_inject.png) | ![状态诊断](docs/screenshots/desktop_status.png) |
| **快门音效转换** | **USB3 PC Remote 接收** |
| ![快门音效](docs/screenshots/desktop_sfx.png) | ![照片接收](docs/screenshots/desktop_receive.png) |

其余截图见 [`docs/screenshots/`](docs/screenshots/)。

## 快速开始

1. 下载 `A7R3-SD-Installer-v0.4.2.zip` 并解压，运行 `A7R3-SD-Installer.exe`（首次运行可能触发 SmartScreen，请核对 SHA-256）。
2. 在「一键固化」页选择存储卡（默认只显示可移动卷；本地盘 / 读卡器需手动展开并二次确认，只读目标会被拒绝）。
3. 在「资源包」页确认内存注入插件版本（默认内置最新稳定版，联网自动更新；也可手动选择）。
4. 回到「一键固化」页执行写入：应用会先校验清单与源文件、备份将被替换的文件，再事务式写入并校验。
5. 把存储卡插入相机，在相机设置第 7 页手动点一次「**一键注入**」。每次彻底冷启动后都需要手动点一次；插件本体只加载到内存，断电后消失。
6. 如出现「一键注入」没反应：先确认已升级到 v0.4.2 并在「相机入口」重新执行过一次固化安装（机内加载器应为 v1.2，日志带 `SDK_LDR_VER=v1.2`）。

完整步骤、风险确认与排查见 [`docs/使用说明.md`](docs/使用说明.md)。

## 版本历史

每个版本的独立发布说明在 [`docs/releases/`](docs/releases/README.md)，简要总表见 [`CHANGELOG.md`](CHANGELOG.md)，并同时归档为主仓库的 [GitHub Releases](https://github.com/TuTaciiefn/A7R3-SD-Installer/releases)。

| 版本 | 日期 | 说明 |
| --- | --- | --- |
| [v0.4.2](docs/releases/v0.4.2.md) | 2026-12-31 | 内置并安装固化入口加载器 v1.2，修复 v3.6.x 插件「一键注入」没反应（`/tmp_bt` 1 MiB 写不下） |
| [v0.4.1](docs/releases/v0.4.1.md) | 2026-12-31 | 修复相机入口固化 RAM 自检上传超时；终端复位与重传；分块写入放慢 |
| [v0.4.0](docs/releases/v0.4.0.md) | 2026-12-30 | 桌面端界面功能整合、分级菜单、插件默认最新、在线 LUT 修复、下载包精简 |
| [v0.3.7](docs/releases/v0.3.7.md) | 2026-12-30 | 在线 LUT 自动翻页同步全部公开包；修复「下载最多」排序；插件默认内置最新稳定版 |
| [v0.3.6](docs/releases/v0.3.6.md) | 2026-12-30 | 接入自动错误上报（自动脱敏、离线重试、可关闭） |
| [v0.3.5](docs/releases/v0.3.5.md) | 2026-12-29 | 资源包页新增上游内存注入插件版本选择与自动更新 |
| [v0.3.4](docs/releases/v0.3.4.md) | 2026-12-29 | 修复相机备份阶段 `/tmp_bt` 未挂载导致的失败与误报；收紧失败分类 |
| [v0.3.3](docs/releases/v0.3.3.md) | 2026-12-29 | 界面全面换肤 |
| [v0.3.2](docs/releases/v0.3.2.md) | 2026-12-29 | LUT 工坊默认连接内置仓库，新增上传入口与仓库设置 |
| [v0.3.1](docs/releases/v0.3.1.md) | 2026-12-29 | 在线 LUT 浏览（搜索 / 筛选 / 排序）；官网入口与软件自更新检查 |
| [v0.3.0](docs/releases/v0.3.0.md) | 2026-12-29 | 新增 LUT 工坊；上游功能页与在线 LUT 仓库客户端接口 |
| [v0.2.2](docs/releases/v0.2.2.md) | 2026-12-29 | 修复相机驱动模式切换（Service Mode ↔ MSC）绑定失败 |
| [v0.2.1](docs/releases/v0.2.1.md) | 2026-12-29 | 清理随包私有 LUT；不再把用户自定义 LUT 当作受管理文件 |
| [v0.2.0](docs/releases/v0.2.0.md) | 2026-12-29 | 新增相机入口持久安装与一键回滚；完成真机只读验证 |
| [v0.1.0](docs/releases/v0.1.0.md) | 2026-12-29 | 初版：SD 卡一键固化、事务式写入、校验、备份与回滚 |

## 安全边界（必读）

1. **SD 卡写入不需要管理员，不写相机。** 只管理 `A7R3EXT/` 与 2 个内置 LUT 文件名，不会格式化卡、删除照片、覆盖 `CONFIG.CFG` 等用户数据；随包不含任何私有 / 自定义 LUT，卡上用户自己的其他 LUT 原样保留。
2. **「SD 卡固化」不是开机自动注入。** SD 卡负责携带插件；相机 `/etc` 里的约 13–14 KB 通用加载器（仅首次 / 升级安装）提供「一键注入」入口。每次彻底冷启动后仍需在相机设置第 7 页手动点一次「一键注入」。插件本体每次只加载到内存，断电后消失。
3. **相机入口写入、回滚是高风险操作。** 只支持 A7R3 v3.10；复用上游 `install_persistent_entry.py` 与官方桌面 sidecar；界面必须完成风险确认 + 指定确认词后才会把 `approved_flash` 传给工作器，不会自动执行。写入会替换 `/etc/A7R3PRE.SO`（并涉及 `/etc/ld.so.preload` 与 `/dev/nflasha5` 头部清零），请保留好已有备份。
4. **验证范围如实说明。** v0.2.0 使用连接的 ILCE-7RM3 做过只读提取与只读状态检查；**没有在真机上执行入口写入、清零 WBI、回滚或任何闪存写入**；写入范围用离线虚拟固件验证（17/17 项通过）。加载器 v1.2 的 `/tmp_bt` 扩容效果尚未由本机真机复测（本机无可用相机），依据是上游 v1.2 源码与二进制，需实机确认。
5. **自动更新只改应用私有副本。** 不会改安装目录 / 打包文件；不会自动写 SD 卡；不会连接相机；失败会恢复旧文件与旧资源清单；离线时继续使用当前版本。
6. **上游二进制与源码提交可能不同步。** 自动更新只同步上游实际发布的文件，不把源码新功能误报为二进制已有功能。
7. **自动错误上报可关闭，密钥不入库。** 上报地址与接入密钥可通过 `A7R3_ERROR_REPORT_URL` / `A7R3_ERROR_REPORT_INGEST_KEY` 覆盖；仓库源码未内置密钥，未配置时自动上报关闭。

## 从源码运行

前提：Windows 10/11 x64，Python 3.13。发布 EXE 不需要 Python。

```powershell
cd sd-installer
python -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements-build.txt
.\.venv\Scripts\python.exe tools\prepare_runtime.py
.\.venv\Scripts\python.exe tools\build_worker.py --clean
.\.venv\Scripts\python.exe tools\make_icon.py
.\.venv\Scripts\python.exe -m app.main
```

`prepare_runtime.py` 会清理并重建 `build/runtime`，随后必须重建 worker；`build.ps1` 已按顺序处理。开发模式如果 worker exe 不存在，`camera_worker.py` 会改用 overlay / 随包 root 中的 `desktop/backend/sidecar.py` 与当前 Python。

## 构建与测试

```powershell
cd sd-installer
.\.venv\Scripts\python.exe -m pip install -r requirements-build.txt
powershell -ExecutionPolicy Bypass -File .\build.ps1
```

`build.ps1` 依次执行：暂存上游 SD 资源与 worker 根 → 冻结 sidecar → 生成图标 → 单测 / UI 冒烟 / 对话框截图 / 工作器协议检查 / 源码自检 → 构建单文件 EXE → 组装发布目录与 ZIP。构建需要本仓库根目录的 `sd_card/` 与 `prebuilt/` 资源（或同级的 `a7r3-ram-extension-menu` 克隆）；构建不会自动 `git pull`。

```powershell
# 单元测试（v0.4.2 交付时 86 项通过，跳过 1 项环境相关只读卷断言）
.\.venv\Scripts\python.exe -m unittest discover -s tests -v
# 真实窗口 + 模拟存储卡全流程
.\.venv\Scripts\python.exe tools\ui_smoke_test.py
# 只读工作器协议检查 / 只读自检
.\.venv\Scripts\python.exe tools\check_worker.py
.\.venv\Scripts\python.exe -m app.main --self-test
```

`--self-test` 只调用 `ping`、`check_env` 和会被上游拒绝的无效 `persistent_entry` 动作，不触发相机写入。构建、验收细节与逐项验证记录见 [`docs/开发与验收说明.md`](docs/开发与验收说明.md)。

## 目录结构

```text
sd-installer/
├── README.md                 # 本主页
├── CHANGELOG.md              # 简要版本总表
├── build.ps1                 # 重建并打包（单测 → 冻结 → EXE → 发布目录）
├── run_app.py                # PyInstaller 入口
├── requirements-build.txt    # 构建依赖（PySide6 / PyInstaller / …）
├── LICENSE                   # GPL-3.0（与仓库根一致）
├── THIRD_PARTY_NOTICES.md    # 第三方来源与许可
├── app/
│   ├── main.py               # GUI 入口、日志、--self-test / --screenshot
│   ├── core/                 # sd_manager / upstream_update / camera_worker / lut_repo / error_report …
│   └── ui/                   # Qt Widgets 界面、主题、对话框、线程
├── tools/                    # prepare_runtime / build_worker / build_gui / ui_smoke_test / package_release …
├── tests/                    # 单元测试（SD 事务、驱动恢复、自动更新、LUT、错误上报 …）
├── assets/                   # 图标、logo、版本资源
├── vendor/loader_v1.2/       # 固化入口加载器 v1.2 源码与二进制（来自上游 feat/persistent-entry-flash）
└── docs/
    ├── 使用说明.md            # 用户手册
    ├── 开发与验收说明.md       # 开发、构建与验收快照
    ├── ERROR_REPORTING_API.md # 自动错误上报接口规范
    ├── LUT_REPOSITORY_API.md  # 在线 LUT 仓库接口规范
    ├── releases/             # 逐版本发布说明（v0.1.0 → v0.4.2）
    └── screenshots/          # 界面截图
```

## 许可证与来源

- 上游项目：[Kevin2651486613/a7r3-ram-extension-menu](https://github.com/Kevin2651486613/a7r3-ram-extension-menu)，GPL-3.0（见仓库根 [`LICENSE`](../../LICENSE)）。
- 本封装与构建脚本按 GPL-3.0 分发，第三方来源见 [`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md)。
- 默认 18 组 LUT 包另有上游随附 MIT 许可；`vendor/loader_v1.2/` 来自上游 `feat/persistent-entry-flash` 分支（GPL-3.0）。
- 本应用不是 Sony 或上游作者的官方发布物，不包含索尼原厂固件或专有库。
