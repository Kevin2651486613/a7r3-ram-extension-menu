# macOS USB 独占绕过与 Service Mode 进入（实验性，SIP 保持开启）

适用：Sony ILCE-7RM3（v3.10），macOS 15.3+（实测 macOS 27.3 / Apple M2 Pro），SIP 开启。

## 背景

1. 相机在 Mass Storage 模式下，`IOUSBMassStorageInterfaceNub` / `IOUSBMassStorageDriver` 独占 USB 接口 0。libusb 能枚举并读取设备/配置描述符，但 `claim_interface(0)` 返回 `LIBUSB_ERROR_ACCESS`（Errno 13）；系统日志为：
   `USBInterfaceOpen: another process has device opened for exclusive access`。
   推出存储卡、修改 USB LUN 设定均不能解除占用。
2. macOS 15.3+ 上，libusb 1.0.29 使用的旧 `IOUSBLib` 路径（`IOCreatePlugInInterfaceForService`）对存储类设备返回 `e00002be`（out of resources）。统一日志里对应 `kTCCServiceSystemPolicyRemovableVolumes` 被 `sandboxd` 拒绝（普通用户与 root 都会遇到）。
3. 绕开方式：用 `IOUSBHostObjectInitOptionsDeviceCapture`（需要 root 或受管 entitlement）捕获整台设备，再打开 interface 0。但要让 root 进程通过 TCC 的可移动卷检查，需要一个已获用户“可移动卷”授权的 App 来派生该 root 子进程；用 ad-hoc 签名的 .app + 一次系统 TCC 授权弹窗即可实测通过。

> 说明：该方案只解决“项目在 macOS 上访问相机”这一前置问题。相机端的纯内存插件部署仍走项目原有流程（`SonySenserAuthDevice` → Service Mode → `deploy`），不会写入 Flash，也不需要关闭 SIP。

## 组件

- `A7R3USBCapture.m`：编译为 `A7R3 USB Capture.app`（`LSUIElement`）。
  - `prompt` 模式：以普通用户身份遍历 `/Volumes/*` 并访问各卷，触发 macOS 的“可移动卷”TCC 授权弹窗，用户点“允许”。
  - `spawn` 模式：以普通用户启动后，通过 `posix_spawn` 以最小环境启动 setuid-root 的 `/tmp/a7r3_suid_capture`（日志以 `O_NOFOLLOW` 打开），使 root 子进程继承该 App 的 TCC 授权链。
  - 无参数：只读捕获测试（打印设备/接口/端点并恢复设备），用于验证环境。
- `a7r3_bridge_helper.m`：setuid-root 桥接助手（安装为 `/tmp/a7r3_suid_capture`，owner root，mode 4755）。
  - 固定目标设备为 `054c:0bff`、固定 socket 为 `/tmp/a7r3_bridge.sock`，不读取任何外部配置文件，因此不存在路径穿越或配置文件 TOCTOU 问题。
  - 用 `IOUSBHostObjectInitOptionsDeviceCapture` 捕获设备，`configureWithValue:1 matchInterfaces:NO`，打开 interface 0，取 bulk pipe `0x81`(IN) / `0x02`(OUT)，在 Unix socket 上提供 `CTRL/CTRLIN/BULKOUT/BULKIN/PING/CLOSE` 行协议。socket 建于 `/tmp` 后校验为 root 所有的 socket 文件，再 `lchown` 给调用用户并 `chmod 0600`（仅调用用户可读写）。
- `a7r3_bridge_auth_stage1.py`：连接桥接 socket，用项目的 `SonySenserAuthDevice` 对 `054c:0bff` 完成认证；相机会重新枚举为 `054c:0336`（Service Mode）。
- `mac_service_auth_stage2.py`：在 `0336` 上通过 libusb 访问。**必须先构造 `SonySenserAuthDevice(d.driver)` 再 `claim_interface(0)`**：`UsbDevice.__init__` 会调用 `reset()`，而在 Darwin 上我们自己的 user client 会让 `is_kernel_driver_active()` 返回 True，随后 detach 会报 `LIBUSB_ERROR_ACCESS`。构造完成后再 `claim_interface(0)`、`start()/authenticate()`、`setTerminalEnable(True)`，并用 `readHasp()` 验证。
- `app-template/`：App 的 `Info.plist` 与 entitlements 模板（普通占位 bundle id `com.example.a7r3usbcapture`）。

## 使用步骤

在仓库根目录执行（需要 Python 3.10+ 环境并安装项目依赖，需一次管理员密码）：

```sh
APP="/tmp/A7R3 USB Capture.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS"

# 1) 编译 app 可执行文件
clang -fobjc-arc -fmodules -framework Foundation -framework IOKit -framework IOUSBHost \
  -o "$APP/Contents/MacOS/A7R3USBCapture" tools/macos/A7R3USBCapture.m
cp tools/macos/app-template/Info.plist "$APP/Contents/Info.plist"
xattr -cr "$APP"
codesign --force --sign - --identifier com.example.a7r3usbcapture \
  --entitlements tools/macos/app-template/A7R3USBCapture.entitlements "$APP"

# 2) 编译并安装 setuid-root 桥接助手
clang -fobjc-arc -fmodules -framework Foundation -framework IOKit -framework IOUSBHost \
  -o /tmp/a7r3_bridge_helper tools/macos/a7r3_bridge_helper.m
sudo install -o root -g wheel -m 4755 /tmp/a7r3_bridge_helper /tmp/a7r3_suid_capture

# 3) 触发 macOS“可移动卷”授权：屏幕上弹窗后点“允许”
open -a "$APP" --args prompt

# 4) 相机处于 Mass Storage（054c:0bff）时切换到 Service Mode
open -a "$APP" --args spawn
python3 tools/macos/a7r3_bridge_auth_stage1.py

# 5) 在 054c:0336 上认证、开启终端
python3 tools/macos/mac_service_auth_stage2.py

# 6) 运行项目原有流程
python3 tools/a7r3_addon_console.py init-camera
python3 tools/a7r3_addon_console.py deploy
```

部署完成后用下面的片段发送 StopSenser，让相机退出 Service Mode 回到普通大容量存储模式（纯内存插件保留在 `im.elf` 中，直到相机断电）：

```python
import sys, time
sys.path.insert(0, "tools"); sys.path.insert(0, "tools/vendor")
import usb.util
from pmca.commands.usb import importDriver, getDevice
from pmca.usb.sony import SonySenserAuthDevice
with importDriver("libusb") as drv:
    d = getDevice(drv)
    a = SonySenserAuthDevice(d.driver)          # 必须在 claim 之前构造
    usb.util.claim_interface(d.driver.backend.dev, 0)
    a.stop()
```

## 实测记录与限制

- 环境：Apple M2 Pro、macOS 27.3、SIP 开启、Python 3.10.17、PyUSB 1.3.1；相机 ILCE-7RM3 固件 3.10。
- `init-camera` 成功（exit 0），3 个依赖库通过 MD5 校验；`deploy` v3.2 成功，15 项钩子 `[OK]`。
- TCC 授权与 App 的签名/路径绑定：重新编译或移动 App 后需要重新触发一次“可移动卷”弹窗授权。App 的 bundle id 可自行修改，只要签名时 `--identifier`、Info.plist 保持一致。
- 目前只支持 `054c:0bff`（桥接阶段）以及上述端点中的 bulk `0x81`(IN) / `0x02`(OUT)，实验性代码，按现状提供，建议仅在测试相机上使用。
- **用完请删除临时 setuid 助手**：`sudo rm -f /tmp/a7r3_suid_capture`；同时建议清理 `/tmp/a7r3_bridge.sock`、`/tmp/a7r3_capture_spawn.log`、`/tmp/a7r3_spawn_done.log`、`/tmp/a7r3_tcc_prompt.log`，以及 App 与系统设置中对应的 TCC 记录。
- 本目录不包含 Sony 固件或任何预编译产物；需要本机安装 Xcode Command Line Tools（clang、IOUSBHost/IOKit 框架）。
