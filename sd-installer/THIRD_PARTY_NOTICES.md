# 第三方与开源声明

本应用是独立封装，不是上游索尼或相机作者的官方产品。

- **a7r3-ram-extension-menu**：https://github.com/Kevin2651486613/a7r3-ram-extension-menu
  - 许可证：GNU General Public License v3.0（见随包 `LICENSE.txt`）。
- 随包基线提交：`c07d589533e7b92552a668d1d1c8e2906889d7e8`（main，2026-12-29）；随包预编译 SD 资源包来自上游同步的 `80af8d4`（2026-12-26）。
  - 随包复制并再分发其 `sd_card/`（上游同步于 `80af8d4`，2026-12-26）、`prebuilt/`、`tools/`、`src/`、`docs/`、`desktop/backend/sidecar.py` 以及其 Python 工具的运行所需依赖。
  - 本应用构建脚本在暂存副本 `install_persistent_entry.py` 中施加两处兼容补丁：① 支持环境变量 `A7R3_CAMERA_BACKUP_DIR`，把相机备份写到持久的本地应用数据目录；② 将 `con.get_im_pid(..., require_pid_158=False)` 调整为匹配当前上游 `get_im_pid(sh, force=False)` 的调用，避免真实相机只读检查在进入服务模式后抛 `TypeError`。补丁不改变相机写入命令、白名单或安全校验。
- v0.2.x 起支持自动更新上游仓库到应用私有副本（白名单、Git blob SHA 校验、失败回滚），更新仍以原项目 GPL-3.0 发布的源码/产物为来源；源码与许可证随应用在仓库中提供。
  - 上游 `DISCLAIMER.md` 与操作手册随工作区仓库保留；使用前请阅读。
- **默认 18 组 LUT 包**：上游随附 `prebuilt/LICENSE-default-18-MIT.txt`，适用 MIT 许可；已一并放入应用运行资源。
- **Qt / PySide6**：Qt for Python（LGPL-3.0 / GPL-3.0 等，取决于分发方式）。本应用按 GPL-3.0 开源分发，并随包附带完整源码。见 https://www.qt.io/licensing/ 与 PySide6 的许可文件。
- **PyInstaller**：GPL-2.0-or-later（含 bootloader 例外），用于冻结 Python 程序。见 https://pyinstaller.org/。
- **pyusb、pycryptodomex、keystone-engine、NumPy、libusb-win32 / libusb0.dll、WDI（wdi-simple.exe）**：上游相机工具链原有依赖，随冻结工作器一起分发，遵循各自许可证；详见上游仓库 `CREDITS.md`、`LICENSE` 以及各包元数据。
- **Windows、Sony、ILCE-7RM3、A7R3** 等名称仅用于兼容性说明，商标归各自权利人所有。

本应用不包含索尼原厂固件或专有库；相机写入功能只调用上游已提供的入口安装工具，并且只有用户主动授权时才会执行。
