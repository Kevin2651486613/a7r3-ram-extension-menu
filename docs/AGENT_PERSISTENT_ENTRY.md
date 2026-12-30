# 给 Agent：持久化入口与 SD 卡部署手册

适用分支：`feat/persistent-entry-flash`。写给后续接手的 Agent，目的是在不依赖电脑的情况下，让相机开机后按 EXEC 加载 SD 卡上的插件。

## 1. 当前状态（2026-12-04 截止）

| 位置 | 内容 | 校验值 |
|---|---|---|
| 相机 nflasha10（/etc，vfat）| `/etc/ld.so.preload`（16 B，内容 `/etc/A7R3PRE.SO\n`）| 已通过读回校验 |
| 相机 nflasha10（/etc）| `/etc/A7R3PRE.SO`（12808 B）| md5 `ec8eda0e7ce8c877f108d39e8b1485cc` |
| 相机 nflasha5 | WBI 头部 64 B 全零（冷启动，不重建快照）| 保持不动 |
| SD 卡 A7R3EXT | `PLUGIN.SO`（165848 B，含 kmod 加载）| sha256 `c3e5f2f5e5bd5804c165a74d3574c1badcfe0455e1d495c81c262cf5558b6f67` |
| SD 卡 A7R3EXT | `LUT_PRB.KO`（3856 B，只读探针）| sha256 `5b1e86873c28c1be5c9f8bdb2e87dcfa4bb13c8a154fd27627473921cd49fdff` |
| SD 卡 A7R3EXT | `FL4.KO`（17408 B，LUT 内核模块）| sha256 `aed986988b4fd487b8b9fd8af18e6c48c2698dce420d9b6f07c700f4c48ab4d6` |
| SD 卡 A7R3EXT | `DUALHUD.BIN`（2392 B，直方图 payload）| sha256 `9f3218d5231a5b78fa5cfb8976db480b2527e5e919cf2d6ae4ae13b064ec4bc1` |
| SD 卡根目录 | `LUT\default-18.bin`（38832 B，ZVLOOK01，18 组内置风格包）| sha256 `10324993f97fbacf9772739eb8afb8ac84bbd7f244bb5510ac8b588d3d13484f` |
| SD 卡 A7R3EXT | `TOOLS/`（gen_dual_hud_payload.py、env_config.py、README.txt）| 与仓库内同名文件一致 |

用户已在实机上确认：入口生效，EXEC 后插件从 SD 卡加载，直方图可选。2026-12-04 实测：正常开机后按 EXEC，日志依次为 `SDK_DUAL_PAYLOAD=SD`、`SDK_KMOD=FL4_OK`、`SDK_LUT_LOADED`、`SDK_LUT_READY=0x10012`（18 组风格，全部来自卡上 `LUT\default-18.bin`），`SDK_TOAST_SHOWN`。失败弹窗仍未实现。

## 1.5 2026-12-23 入口升级（2 MiB 匿名 mmap 缓冲 + 原子 CAS）

旧版 `/etc/A7R3PRE.SO`（12808 B，md5 `ec8eda0e7ce8c877f108d39e8b1485cc`，sha256 `01bf55fd...`）写死了 `PLUGIN_CAP = 512 KiB` 的静态 `.bss` 缓冲，无法加载新版 `full`（`671,780 B`）/ `photo`（`609,424 B`）插件。

新版 `src/loader/a7r3_flash_loader.c` 改动：
- `PLUGIN_CAP` 提升为 `2 MiB`（严格 `< 2,097,152 B`），改为在 `ldr_run()` 内通过 `a7r3_mmap2(MAP_PRIVATE|MAP_ANONYMOUS)` 临时申请，写回校验完成（及任何异常退出路径）后立刻 `a7r3_munmap()`，再调用 `dlopen()`；非 `im.elf` 进程 `.bss` 从 `~715 KiB` 降至 `~187 KiB`。
- `a7r3_loader_trigger()` 的 `g_state` 改为 ARMv7 原生 `ldrex`/`strex` 原子 CAS，消除双击竞态。
- 新增 `SDK_LDR_CAP=` / `SDK_LDR_MMAP_FAIL` / `SDK_LDR_TOO_BIG` 日志标记。
- 新增 `libObj.so` `TextSprite::SetString`（GOT `0x0121aa9c`，同时兼容冷启动 lazy PLT0 `0x000fc3dc` 与已解析 `0x005dbe09`）纯内存钩子，将原「认证标识」（`0x0204ecba/bb/bc`）改为「一键注入」/「从 SD 卡加载拓展菜单。」/「确定加载拓展菜单？」；主分支 `a7r3_native_tab7.c` 已改为链式调用 `g_orig_text_setstr_got`，注入前后文案保持一致。
- 构建产物：`build/a7r3_loader_preload.so`（**v1.2**，`14,048 B`，sha256 `19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d`，md5 `f6a8f00291d78e3155382ee2bd51a469`）。
- 升级命令（**闪存写入，仅替换 `/etc/A7R3PRE.SO`，不动 `/etc/ld.so.preload`**）：
  `python3 -I tools/camera_dump/preload_write.py upgrade --approved-stage`
- `tools/build_entry_artifacts.sh plugin` 已改为委托 `tools/build_addon.py`。

## 2. 构建产物

```bash
# A7R3PRE.SO（入口库）：src/loader 以 -DA7R3_PRELOAD_MODE=1 编译
tools/build_entry_artifacts.sh preload
# 期望 sha256 19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d (v1.2)

# PLUGIN.SO（SD 卡插件）：直接从本分支的 src/ 编译（已合并 origin/main，含 LUT、gesture、frame mask）
A7R3_FW_LIB_DIR=/path/to/firmware/lib tools/build_entry_artifacts.sh plugin
# 本地构建 sha256 c3e5f2f5e5bd5804c165a74d3574c1badcfe0455e1d495c81c262cf5558b6f67（含 ko 加载模块，编译结果可复现）
```

- `preload` 会校验 sha256，不一致即失败。`plugin` 只打印 sha，需要与上面的值比对。
- `plugin` 需要含 `libc-2.11.2.so`、`libdl-2.11.2.so`、`libpthread-2.11.2.so` 的固件 `/lib` 目录。
- 直方图 payload 由 `tools/gen_dual_hud_payload.py --uxc <viewStlrec.uxc>` 生成，输出应为 sha `9f3218d5…`。该工具会校验 uxc 的 SHA-256，不匹配 v3.10 原厂文件时拒绝生成，不能绕过。
- 卡上的 `A7R3EXT\PLUGIN.SO` 已在 2026-12-04 替换为上面的新构建（sha `c3e5f2f5…`），修复前的版本（sha `47b1d621…`，LUT 扫描无法访问卡上目录）备份于 `build/card_backup/PLUGIN_before_lut_abi_fix_sha47b1d621.so`。

## 3. 在 nflasha10 固化入口（分阶段，每阶段需单独批准）

入口由 `tools/camera_dump/preload_write.py` 执行。它只允许白名单内的命令，写入后做 md5 读回。阶段必须按顺序执行，每个写入阶段前都要重新做只读检查。

**前置条件**
- 相机处于服务模式，USB 已连接，电池装好。
- 用户明确批准本次要执行的阶段（例如「批准 lib 阶段」）。

**步骤**

1. **只读检查**（不写闪存）。确认现状：
   ```bash
   # 通过 preload_write.py 的 open_service_session 发送，或服务终端手动执行
   /bin/busybox ls -l /etc/ld.so.preload /etc/A7R3PRE.SO
   /bin/busybox md5sum /etc/A7R3PRE.SO
   ```
   若两个文件都已存在且 md5 为 `ec8eda0e…`，入口已经固化，不需要重复写入。

2. **完整读回备份**（需批准，仅上传到 /tmp_bt 即 RAM，不写闪存）：
   ```bash
   python3 -I tools/camera_dump/nf10_backup.py live --approved-camera-upload --out build/camera_dump
   ```
   输出 `nflasha10_live_<时间>.bin` 与 json。备份的 md5 必须与设备读前、读后的 md5 一致，且所有块 CRC 通过。没有这份备份，不做任何写入。

3. **RAM 测试**（不写闪存）：
   ```bash
   python3 -I tools/camera_dump/preload_write.py ram --approved-stage
   ```
   期望输出 `ram_md5_ok: True` 与 `PRELOAD_OK`。

4. **lib 阶段**（**闪存写入，需批准**）：创建 `/etc/A7R3PRE.SO`。此时 ld.so 尚未读取它，对进程没有影响。
   ```bash
   python3 -I tools/camera_dump/preload_write.py lib --approved-stage
   ```
   期望 `etc_lib_md5_ok: True`，md5 为 `ec8eda0e…`。

5. **activate 阶段**（**闪存写入，需批准**）：创建 `/etc/ld.so.preload`。之后每个**新**动态进程都会加载入口库，立即生效。
   ```bash
   python3 -I tools/camera_dump/preload_write.py activate --approved-stage
   ```
   期望 `etc_pre_md5_ok: True`，之后的探测命令能正常输出。

6. **冷启动**（需批准）：已运行的 im.elf 不会加载 preload，只有冷启动后的新 im.elf 才会加载。在服务模式下执行 `/bin/busybox reboot`，然后检查：
   ```bash
   # 找到 im.elf 的 PID，确认其 maps 中包含 A7R3PRE.SO
   /bin/busybox grep A7R3PRE /proc/<im.elf 的 PID>/maps
   ```
   冷启动后 nflasha5 头部必须仍为全零（若被改成有效头部，热启动会跳过 ld.so.preload，入口失效）。

**风险**
- activate 之后，任何新进程都会加载入口库。若库在非 im.elf 进程中出错，busybox 和服务 shell 可能死掉，相机可能重启（实测内核 cmdline 含 `exception.reboot=1`）。
- 回滚需要一个可用的 shell，必须在 activate 之前确认服务终端可用。
- 入口库的 poller 只在 im.elf 中工作（constructor 检查 comm == im.elf 且 `/etc/a7r3_off` 不存在）。
- Pico 救援路线的 nflasha10 覆盖在工具链中有设计，但在本相机上未实际验证。

## 4. 回滚（restore，需单独批准）

```bash
python3 -I tools/camera_dump/preload_write.py restore --approved-stage
```

它只执行一条命令：`busybox rm -f /etc/ld.so.preload /etc/A7R3PRE.SO`。这是闪存写入，需要自己的批准。回滚后：
- 新进程不再加载入口库；
- 已运行的 im.elf 仍带着入口库，需要冷启动才会完全还原；
- 文件系统残留的数据块不会被清零（`rm` 不擦除数据），这是可接受的。

## 4.5 内核模块（a7r3_fl4.ko）加载，从 SD 卡进行

LUT 功能依赖内核模块 `a7r3_fl4.ko`。插件在 EXEC 之后、LUT 安装之前调用 `a7r3_kmod_ensure_fl4()`（`src/modules/a7r3_kmod.c`），流程如下，全部失败即关闭（fail closed）：

1. `/proc/modules` 已有 `a7r3_fl4`：直接返回，日志 `SDK_KMOD=ALREADY`。
2. 从卡上读取 `A7R3EXT\LUT_PRB.KO`（只读探针），校验 ARM32 ET_REL，然后 `init_module`。
3. 读取内核日志，只看最后一次探针运行（从 `a7r3_lut_probe: syms` 开始）：必须有 `verified X/X sites`（X 为全部点位数，且 X ≥ 6，即全部点位都匹配），且不能有 `MISMATCH` 或 `unreadable`。否则日志 `SDK_KMOD=PROBE_FAIL`。
4. 无论结果如何，都用 `delete_module` 卸载探针。
5. 读取 `A7R3EXT\FL4.KO`，校验后 `init_module`，确认 `/proc/modules` 中出现 `a7r3_fl4`，日志 `SDK_KMOD=FL4_OK`。

其它日志：`SDK_KMOD=NO_PROBE`、`NO_FL4`、`FL4_MISSING`，以及 `SDK_KMOD_PROBE_RC=` / `SDK_KMOD_FL4_RC=`（返回码的相反数）。

**卡上需要的文件**

| 卡上路径 | 来源 | sha256 |
|---|---|---|
| `A7R3EXT\LUT_PRB.KO` | `prebuilt/a7r3_lut_probe.ko`（3856 B）| `5b1e86873c28c1be5c9f8bdb2e87dcfa4bb13c8a154fd27627473921cd49fdff` |
| `A7R3EXT\FL4.KO` | `prebuilt/a7r3_fl4.ko`（17408 B）| `aed986988b4fd487b8b9fd8af18e6c48c2698dce420d9b6f07c700f4c48ab4d6` |

> 注意（2026-12-04 合并 `feat/native-tab7-a1` 后）：上表是卡上**旧版**内核模块（6 点位探针）。源码已更新为 10 点位探针，并新增 bulb14 / aspect43 的内核侧支持。用 `python3 -I tools/build_lut_kmod.py --llvm-bin /usr/bin` 重建后得到 `build/a7r3_lut_probe.ko`（sha `cb58db27…`）、`build/a7r3_fl4.ko`（sha `4d42dcca…`）、`build/a7r3_bulb14.ko`。这些新构建**尚未复制到卡上，也未在相机上测试**。

**性质与风险**
- 这是内核代码，不是用户态库。出错可能导致内核 oops，相机会重启（cmdline 中 `exception.reboot=1`）。
- 不写闪存。模块只在本次开机生效，重启后丢失；每次开机都要重新 EXEC 加载。
- 需要 `CAP_SYS_MODULE`。im.elf 以 root 运行、能力完整，但这一点在本相机上未验证。
- av-cam 的 hook 地址只对固件 v3.10 有效（基址 `0x635c6000`）。
- 模块的 vermagic 是 `3.0.27_nl-rt106+ SMP preempt mod_unload ARMv7`，与相机内核一致。
- 本流程未在相机上实测。主机测试 `tools/test_plugin/test_kmod_host.c` 覆盖了门控的全部分支（13 个场景，并验证了 3 个变异都会被检测到）。

**不要把 `.ko` 加进开机入口**（`/etc/A7R3PRE.SO`）。那样需要修改入口库，即闪存写入，需要单独批准。当前方案只在 EXEC 之后加载。

## 5. 驱动换回大容量存储后放置 PLUGIN.SO 与 DUALHUD.BIN

相机在服务模式下用 `/bin/busybox reboot` 重启后，会以大容量存储（MSC）重新枚举，SD 卡出现在电脑上（卡的卷标通常为 `DSC`，设备 `sdX1`）。这一步只写 SD 卡，不写闪存。

1. 确认卡已挂载，记下挂载点（例如 `/run/media/<用户>/<卷标>`）。
2. 备份卡上原有的 `A7R3EXT/PLUGIN.SO`（如果存在）。
3. 复制两个文件，路径必须完全一致：
   - `A7R3EXT\PLUGIN.SO` ← `build/demo_native_tab7_ram_sd_payload.so`（sha `c3e5f2f5…`）
   - `A7R3EXT\DUALHUD.BIN` ← `build/dual_hud_payload.bin`（sha `9f3218d5…`）
   - `A7R3EXT\LUT_PRB.KO` 与 `A7R3EXT\FL4.KO` ← `prebuilt/`，见第 4.5 节（LUT 需要）
   - `LUT\default-18.bin` ← `prebuilt/default-18.bin`（sha `10324993…`，完整 LUT 风格包；插件会扫描卡上 `LUT\` 与 `ZVC\` 目录中第一个有效的 `.bin`）
   - 可选：`A7R3EXT\TOOLS\` ← `build/card_stage/A7R3EXT/TOOLS/`（只放工具，不放 uxc）
4. 复制后逐个计算 sha256，与上表比对。
5. `sync`，然后卸载卡（Linux 下 `udisksctl unmount -b /dev/sdX1`）。
6. 正常开机（重启或断电再上电），按一次 EXEC。

加载器会在所有已挂载的 mmc 盘符（A 至 Z）中查找第一个含 `A7R3EXT\PLUGIN.SO` 的卡，所以盘符不必固定为 A。直方图 payload 的查找顺序是：先 `/tmp_bt/dual_hud_payload.bin`（电脑部署时上传，每次开机丢失），找不到再查卡上的 `A7R3EXT\DUALHUD.BIN`。

## 6. 验证与日志标记

- 直方图：EXEC 后直方图行可选即表示 payload 已加载（来源见日志）。
- 日志标记（写入 `/tmp_bt/addon.log`，需电脑经服务模式读取）：
  - `SDK_DUAL_PAYLOAD=TMP` 表示从 /tmp_bt 加载；
  - `SDK_DUAL_PAYLOAD=SD` 表示从 SD 卡加载；
  - `SDK_DUAL_PAYLOAD=NONE` 表示两处都没有，直方图保持灰色。
- toast：插件安装成功后显示 `EXT LOADED`，日志标记 `SDK_TOAST_SHOWN`。
- 本地测试：
  ```bash
  cc -std=gnu99 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -I src -I src/core -I src/modules \
     tools/test_plugin/test_dual_payload_host.c -o build/test_dual_payload_host && ./build/test_dual_payload_host
  ```

## 7. 已知未完成项

- 失败弹窗未实现：需要修改加载器（闪存变更，需批准）。
- 插件 SD 文件没有 hash 锁定，当前只靠 ELF 检查和卡内路径。
- 直方图 payload 只在插件安装时读一次，所以每次开机都要按一次 EXEC。
- 本文档中的路径和命令基于本机环境验证；换机器时需要重新设置 `A7R3_FW_LIB_DIR` 等环境变量。
