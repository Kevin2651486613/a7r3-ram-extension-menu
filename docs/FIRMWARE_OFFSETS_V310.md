# Sony ILCE-7RM3 (A7R3 v3.10) 互操作性地址偏移与协议笔记

> **合规声明**：本文档仅为纯内存软件互操作性研究与二次开发整理的**内存偏移笔记与协议签名**，不含任何源自原厂固件的二进制代码、镜像或受版权保护的静态资源。所列参数已在 **ILCE-7RM3 / 固件 v3.10** 上实测校验，切勿套用于其他固件版本或未经验证的机型。

---

## 1. 系统基础库 (`libc` / `libdl`) 与物理显存

| 模块 / 资源 | 符号 / 角色 | 偏移 / 物理地址 | 说明 |
| --- | --- | --- | --- |
| `/lib/libc-2.11.2.so` | SVC 系统调用跳板 | `+0x00024F78` | 远程 `ptrace` 执行 `mmap2`/`munmap`/`cacheflush` |
| `/lib/libdl-2.11.2.so` | `dlopen` (Thumb) | `+0x00000BC9` | 远程加载 `/tmp_bt/addon_ram*.so` |
| `/lib/libdl-2.11.2.so` | `dlerror` (Thumb) | `+0x00000E05` | 诊断加载失败原因 |
| 物理内存 `/dev/mem` | `A7R3_PA_RENDER` | `0x202E0200` | `640×480 RGBA4444`，8×8 Morton Z-order，Y 轴翻转 |
| 物理内存 `/dev/mem` | `A7R3_PA_FLIP_A` | `0x23A80000` | `640×480 RGBA4444`，线性行优先，正向 |
| 物理内存 `/dev/mem` | `A7R3_PA_FLIP_B` | `0x23B16000` | `640×480 RGBA4444`，线性行优先，正向 |
| 物理内存 `/dev/mem` | `VPH_CCM_PAGE_PA + 0x300` | `0xF3445300..0xF3445314` | CXD90045 VPH 输出 3×3 CCM MMIO（LCD 与 EVF 共用，11-bit Q2.9，`M_out = (M_rel × M_stock + 256) >> 9` 保留原厂标定，离线已核验，待实机测） |
| 物理内存 `/dev/mem` | `VPH_DEV_PAGE_PA + 0xA8C` | `0x04399A8C` | RTOS 当前活动显示设备 ID（`av-cam.bin 0x7a0982`：`0/1/2 = Rear LCD / 待机`，`3/4 = OLED EVF`；仅 `dev <= 2` 时读写 VPH CCM） |

> `/dev/mem` 必须以 `O_RDWR | O_SYNC`（ARM Linux `0x101002`）打开；系统调用号 `SYS_FUTEX = 240`，`FUTEX_WAIT_PRIV = 128`，`FUTEX_WAKE_PRIV = 129`。

---

## 2. `libObj.so` 偏移表

> **重要提醒**：`libObj.so` 的第二个 `PT_LOAD`（RW 数据段，涵盖虚表和 `.got`）在内存中的虚拟地址比文件偏移多 **`+0x8000`**（例如虚表文件偏移 `0x011fe15c` 对应的运行时内存偏移为 `0x0120615c`）。下表均为**运行时相对于 `libObj.so` 基址的偏移**：

| 符号 / 用途 | 类型 | 相对基址偏移 | 来源模块 |
| --- | --- | --- | --- |
| `ioctl` | GOT 槽 | `0x0121cad0` | `a7r3_fb.h` |
| `osal_rcv_msg_tmo` | GOT 槽 | `0x0121c8c0` | `a7r3_input.c` |
| `osal_free_msg` | GOT 槽 | `0x0121c7a8` | `a7r3_input.c` |
| `osal_valloc` | GOT 槽 | `0x0121c35c` | `a7r3_input.c` |
| `osal_snd_msg` | GOT 槽 | `0x0121ca94` | `a7r3_input.c` |
| `InfraInput::GetPhy` | GOT / Real (Thumb) | GOT `0x0121c990` / Real `0x0084b701` | `a7r3_input.c` |
| `InfraInput::GetEv` | GOT / Real (Thumb) | GOT `0x0121ac2c` / Real `0x0084c765` | `a7r3_input.c` |
| `s_InfraTp` 指针 | 全局指针 | `0x012d4ebc` | `a7r3_input.c` |
| `s_InfraInput` 指针 | 全局指针 | `0x012d4ee8` | `a7r3_input.c` |
| `TextSprite::SetString(res_id)` | GOT / Real (Thumb) | GOT `0x0121aa9c` / Real `0x005dbe09` | `a7r3_entry_cert.c` / `a7r3_native_tab7.c` |
| `TextSprite::SetString(utf8)` | Real (Thumb) | `0x005dbfa1` | `a7r3_entry_cert.c` / `a7r3_native_tab7.c` |
| `GEN_Icon::setScalingFlag` / `setImageFilter` | Real (Thumb) | `0x003cfc4f` / `0x003cfe91` | `a7r3_native_tab7.c`（缩放 105×66 → 91×66） |
| `ResourceManager::getImageSize` | Real (Thumb) | `0x005c63e5` | `a7r3_native_tab7.c`（查询资源像素尺寸） |
| `getResID` | GOT / Real (Thumb) | GOT `0x0121a5c0` / Real `0x00798d31` | `a7r3_dual_hud.c` |
| `RecDtor` | GOT / Real (Thumb) | GOT `0x0121a51c` / Real `0x00798d23` | `a7r3_dual_hud.c` |
| `ResourceLayoutParser` 调用返回点 | Text 返回地址 | `0x0059feca` | `a7r3_dual_hud.c` |
| `PlayStillSingle` | GOT | `0x0121b818` | `a7r3_pb_focus.c` |
| `ObjStillRecorder::ParseRecCntInfoPinCommand` | vtable 槽 / Real (Thumb) | Slot `0x0120615c` / Real `0x008640fd` | `a7r3_shutter_sfx.c` |
| `MWF::ObjMsg::GetMessageId` | GOT | `0x0121c040` | `a7r3_shutter_sfx.c` |
| `MWF::ObjMsg::GetParam` | GOT | `0x0121b470` | `a7r3_shutter_sfx.c` |
| `Backup_read` | GOT | `0x0121c0c0` | `a7r3_shutter_sfx.c` |
| `WidgetSystem::sys_getInstance` | Real (Thumb) | `0x005cc8b9` | `a7r3_perf_fix.c`（`frameStep` 字段位于 `ws + 0x480`） |
| `InputService::SetKeyRepeat` | Real (Thumb) | `0x003c0e01` | `a7r3_perf_fix.c` |
| `WidgetCmnAnimate::startAnimate` / `initAnimate` | GOT / Real (Thumb) | `init` GOT `0x0121aff8` / Real `0x003d6081`、`0x003d63b3` | `a7r3_perf_fix.c`（动画帧数位于 `self + 0x170`） |
| `GEN_FlexItemMove::requestAnimation` | Real (Thumb) | `0x004085f9` | `a7r3_perf_fix.c`（动画帧数位于 `self + 0x170`） |
| `GEN_GridList::reqScrollTo(dir)` / `reqScrollTo(iib)` / `setScrollAreaPos` | GOT / Real (Thumb) | `setArea` GOT `0x0121af24` / Real `0x003d6ae7`、`0x003d8dcb`、`0x003d756d` | `a7r3_perf_fix.c`（滚动插值系数 `fitInterpRate` 位于 `self + 0x364`） |

---

## 3. `viewUnified2.so` 与 `libmpr.so` 偏移表

### `viewUnified2.so`

| 符号 / 状态变量 | 类型 | 相对基址偏移 | 备注 |
| --- | --- | --- | --- |
| `CmnViewSettingNode` 活动菜单树根 | 全局对象 (`40 B`) | `0x00a51c60` | 原生 `count = 6`，可扩展为 `7`（`a7r3_native_tab7.c`） |
| `PAS_MenuListTab` 更新虚表槽 | vtable `+0x1ac` / Real | `0x008bcb7c` / `0x0056ef3d` | 后置摆放第 7 槽与重设底框 `0x020cc146`（底框 `+0x960`, 图标 `+0x1840`, 前景 `+0x2720`） |
| `PAS_MenuListTab` 控件布局 / 行数查询 | 内部函数 (Thumb) | `0x0056d71b` / `0x0056d5c3` | `place_wgt` / `getCurPageRowCount(self, cat, page)` |
| `PAS_MenuListTab` 导航目标槽 (`vptr 0x8bc9d0`) | vtable `+0x1b0` / `+0x1b4` | `0x008bcb80` (`0x56e69b`) / `0x008bcb84` (`0x56e653`) | `a7r3_menu_touch.c`（行/大类一步直达，无 `.text` 改写） |
| `ViewSettingMenu` (`vptr 0x863890`) | `~D1` / `~D0` / `onEvent` | `0x008638b0` (`0x207515`) / `0x008638b4` (`0x207581`) / `0x0086397c` (`0x210b31`) | `state @ +0x04`, `level @ +0x130`, `cat/page/row/opt @ +0x134..+0x140` |
| `PAS_MenuListPopup` 子对象与计数 | 偏移 / Real (Thumb) | `mlt+0x0f7c8` (`max_vis +0x15ac8`, `top +0x15ad4`, `open +0x15ad6`) / `0x0053be95` | 弹窗可见窗口偏移、开关标志与选项数查询 |
| `PAS_MenuListCategorizedItem` (`vptr 0x8bf088`) | vtable `+0x1ac` / `+0x1b0` | `0x008bf234` (`0x57dcc9`) / `0x008bf238` (`0x57d5cd`) | 自定义按键列表（`rows @ +0x1c8`, `row @ +0x1d0`） |
| `PAS_MenuListGroupedItem` (`vptr 0x8b41e0`) | vtable `+0x1ac` / `+0x1b0` | `0x008b438c` (`0x53871d`) / `0x008b4390` (`0x5384f5`) | 功能分配页（`rows @ +0x1c4`, `row @ +0x1cc`） |
| `PAS_MenuDataSelectBelt` / `Caution` 标志 | vptr / 全局状态字 | `0x008b3ad0` / `0x00a6cd2c` (bit 14 = `0x4000`) | 白平衡滚轮基类 / 原厂「不可设定」提示标志 |
| 第 7 大类与顶栏复用图标资源 ID | `.uxc` 资源常量 | 底框 `0x020cc146`、前景 `0x0205cb79`、底色 `0x0205d9b5/b7/b4` | `GEN_Icon::setImage (vtable +0x104)` |
| `CmnViewProcessDataMgr` guard / inst / vptr | 全局单例 | `0x00a48b0c` / `0x00a48b10` / `0x00867ae0` | 槽位 `getValue(+0x0c)`, `isGray(+0x24/+0x2c)`, `isDis(+0x34/+0x38)`, `setVal(+0x44)`, `exec(+0x54)` |
| `CmnViewProcessDataMgr` guard / inst | 全局指针 | `0x00a48b0c` / `0x00a48b10` | `a7r3_entry_cert.c` |
| `CertificationLogo` getter (Thumb) | 函数 | `0x003ec7b9` | `proc_id = 0x10f` |
| `CertificationLogo` guard / inst | 全局指针 | `0x00a6f380` / `0x00a6f384` | `a7r3_entry_cert.c` |
| `CertificationLogo` 原 vtable | `.data.rel.ro` | `0x0088d850` | 槽位：`GRAY=+0x38`, `DIS=+0x48`, `EXEC=+0x68` |
| 原生认证标识文本资源 ID | 资源常量 | `0x0204ecba` / `eb` / `ec` | 标题 / 提示 / 确认弹窗文案 |
| `UserGetLayoutMode` | GOT / Real / Gate1 返回点 | `0x008cd0fc` / `0x0029c411` / `0x001ae78c` | `a7r3_dual_hud.c` |
| `Level` 视图路由虚表槽 | Slot / Real (Thumb) | `0x008602d4` / `0x0017a0b1` | 控件 ID `0xc96d8ddc` -> `0xd1153927` |
| `RES_ID_LEVEL_OUTER` | 布局资源 ID | `0x02008029` | 外层水平仪布局 |
| `ViewSinglePb` vtable `DTOR1` / `DTOR2` | Slot / Real | `0x00861990` (`0x1ead39`) / `0x00861994` (`0x1ead81`) | `a7r3_pb_focus.c` |
| `ViewSinglePb` vtable `OPEN` / `CLOSE` | Slot / Real | `0x00861a40` (`0x1f5a7b`) / `0x00861a44` (`0x1f5b05`) | `a7r3_pb_focus.c` |
| `ViewSinglePb` vtable `EXIT` | Slot / Real | `0x00861a54` (`0x1f79bd`) | `a7r3_pb_focus.c` |
| `GetDispType` | GOT / Real (Thumb) | `0x008cc9d4` / `0x003cdc45` | `a7r3_pb_focus.c` |
| 回放状态字节 | 全局标志 | `CUR_PB_BASE=0x00a6cd2c`, `ENLARGE=0x00a6cd36`, `MOVIE=0x00a6cd53`, `GROUP_STAT=0x00a6e1e8`, `CONT_GRP=0x00a6e1e9` | `a7r3_pb_focus.c` |
| `PerfFix` UI 60fps 7 处 GOT 槽 | GOT 槽（`.plt[0]=0x00152c38`） | `SetKeyRepeat` `0x008cb014`, `startAnim` `0x008cb654`, `initAnim` `0x008cbae8`, `flexAnim` `0x008ccf14`, `gridDir` `0x008ccb28`, `gridArea` `0x008cba2c`, `gridIib` `0x008cc2c4` | `a7r3_perf_fix.c`（实机已验证） |
| 1/4 屏 LUT 侧边浮窗（纯帧缓冲） | 帧缓冲合成 | `flipA`/`flipB`/`render` (`168×416 @ y=32`, 左 `x=0` / 右 `x=472`) | `a7r3_lut_view.c` + `a7r3_fb.c` (`a7r3_fb_panel_*`)：零原生视图劫持，竖排显示 LUT 名与 6 项参数，自动保存与恢复底层原生像素 |

### `viewUnified7.so`（白平衡专用设置页）

| 符号 / 字段 | 类型 | 相对基址偏移 | 备注 |
| --- | --- | --- | --- |
| `ViewWhiteBalance` (`vptr 0x07dd10`) | `~D1` / `~D0` / `onEvent` | `0x0007dd30` (`0x2a6f9`) / `0x0007dd34` (`0x2a741`) / `0x0007ddfc` (`0x2d851`) | `state @ +0x04`, `belt 指针 @ +0x194` |
| `PAS_MenuDataSelectBelt` 内部状态 | 成员偏移 | `list_num @ +0x0af8`, `raw_pos @ +0x0b18` | `list_num = 18`, `cur_pos = raw_pos % 18` |

### `libmpr.so`

| 符号 | 类型 | 相对基址偏移 | 备注 |
| --- | --- | --- | --- |
| `&(s_FeaCore)` 字面量指针 | 指针 | `0x00874b4c` | `a7r3_pb_focus.c` |
| `FeaCore` 原 vptr | vtable | `0x00a0af20` | 拷贝 14 字，替换槽 +7 (`+0x1c`) |
| `FeaCore::SendCallback` (Thumb) | Real | `0x0050c675` | 拦截 `0x40000022` / `0x40000085` |
| `PlayStillSingle` (Thumb) | Real | `0x00881889` | 提取回放 EXIF 缓冲区 |
| `_ZTV17xavcIfo_M4MainRec` + 8 | vtable | `0x00b3fbb8` | MP4 封装虚表；与 `M4Rec` 同处 `0xb3f000` 4KB 页，`a7r3_hevc_mux.c` |
| `_ZTV13xavcIfo_M4Rec` + 8 | vtable | `0x00b3fd08` | 同上，录制/回放两条封装路径都要改 |
| `xavcIfo_CommonRec::SetRecAttribute` (3 参, Thumb) | Real | `0x008fc519` | 虚表槽 `+0x08`；`attr[2]` 为编码类型（`3=AVC`、`0x0f=HEVC`） |
| `xavcIfo_CommonRec::SetRecAttribute` (2 参, Thumb) | Real | `0x008fc4b9` | 虚表槽 `+0x0c` |
| `AddVideoParamSet` / `AddSeqParamSet` / `AddPicParamSet` (Thumb) | Real | `0x008fbfb5` / `0x008fbf29` / `0x008fbe9d` | 虚表槽 `+0x34` / `+0x38` / `+0x3c`，仅用于安装前校验虚表未被改动 |

---

## 4. `libBizFw.so`（音频 `AdfCh` / 异步数据流 / `DmmCh` / 物理内存）

| 类 / 接口 | 偏移 (Thumb) | 常量 / 备注 |
| --- | --- | --- |
| `DataflowInfraCh::sndAsyncDataflowMsg` | `0x00033a29` | 异步消息投递，无 200ms 阻塞 |
| `AdfCh` ctor / dtor | `0x0003a9d1` / `0x0003a399` | `ADF_UNIT_ID = 0x2b`, `ADF_DEST_ID = 0x0058003f` |
| `AdfCh::SysSetTable` | `0x0003b29d` | `APP_UNIT_TYPE = 0x00070817`, `CUSTOM_KIND_ID = 9` |
| `AdfCh::SysSetPath` | `0x0003b3f5` | `path = 3` 为机身扬声器有效通路（`1` 会静音） |
| `AdfCh::SysRequest` | `0x0003b509` | 同步接口（耗时 ~186–205 ms，仅作参考） |
| `AdfCh::SysSetVolume` | `0x0003b62d` | 调节音量 |
| `DmmCh` ctor / dtor / alloc / open / close / free | `0x35ba9` / `0x35b55` / `0x35c19` / `0x35f31` / `0x36039` / `0x36131` | 物理 DMA 音频缓冲句柄管理 |
| `AvbbcPhycMem` ctor / getlog / dtor | `0x0003179d` / `0x000315f5` / `0x00031715` | 物理地址映射到进程虚拟地址 |

### 异步 ADF IPC 消息结构（用于 `sndAsyncDataflowMsg`）

```c
// 设置音频通路消息 (size = 12)
struct adf_setpath_msg {
    uint16_t magic;  /* 0x2004 */
    uint16_t cmd_id; /* 0x0202 */
    uint16_t size;   /* 12 */
    uint16_t ver;    /* 1 */
    uint8_t  path;   /* 3 = 扬声器 */
    uint8_t  pad[3];
};

// 异步触发播放消息 (size = 16)
struct adf_sysreq_msg {
    uint16_t magic;   /* 0x2004 */
    uint16_t cmd_id;  /* 0x0203 */
    uint16_t size;    /* 16 */
    uint16_t ver;     /* 1 */
    uint8_t  req;     /* 1 = START */
    uint8_t  reserve; /* 0 */
    uint8_t  kind_id; /* 内置 0..8 或自定义 9 */
    uint8_t  pad;
    uint32_t loop;    /* 0 = 单次播放 */
};
```

> **Sony ADF 32 字节 BFP 块格式**：采样率 `24000 Hz` 单声道；每块 32 字节描述 31 个采样点——`byte[0]` 低 4 位为左移指数 `lo ∈ [0..8]`（高 4 位 `0` 表示直接 BFP PCM 帧），`byte[1..31]` 为 31 个有符号 `int8_t` 量化值 `q ∈ [-127..127]`；总长度按 64 字节（偶数个块）对齐，最大注册缓冲 `32768` 字节（约 `0.68 s`）。

---

## 5. `libInfraFsys.so`（SD 卡 PrFILE2 LFN 与 TNTFS）

| 符号 | 偏移 / GOT | 作用 |
| --- | --- | --- |
| `Fsys_GetMountDrives` | `0x00017d71` | 枚举已挂载盘符位掩码 |
| `fsys_GetDriveInfoFromPath` | `0x00016af1` | 获取指定盘符 `drv` 对象 |
| `fsys_GetDeviceMutexId` / `fsysDep_UnlockDevice` | `0x00016a11` / `0x00024f09` | 加解锁设备互斥量（`drv + 0x954`） |
| `fsysDep_SetContext` | `0x0002501d` | 绑定线程文件系统上下文 |
| `PrFILE_fsfirst` / `PrFILE_fsnext` | `0x0002033d` / `0x00020531` | 支持长文件名目录枚举（绕过 8.3 限制，`findInfo` 需 `>= 0x828` 字节） |
| `pf2_fopen` / `pf2_fread` / `pf2_fwrite` / `pf2_fsync` / `pf2_mkdir` / `pf2_fclose` | `0x0002cb85` / `0x0002cc31` / `0x0002cd75` / `0x0002cd55` / `0x0002cf71` / `0x0002c9f9` | 长文件名文件读写与建目录（FAT/PrFILE2） |
| `mcmn_drv_tntfs_fopen/fread/fwrite/fsync/mkdir/fclose` GOT | `0x0006b698` / `0x0006b8b8` / `0x0006b9d0` / `0x0006bd90` / `0x0006bf34` / `0x0006b7e4` | exFAT/TNTFS 驱动 GOT 兜底（直调见 `libInfraMediaCommon.so`：`0x1aa89/1ac6d/1ad51/1aef5/1a0a1/1abb1`） |

---

## 6. Backup 参数 ID 与 OSAL 输入按键码

### Backup IDs（经 `libObj Backup_read` 线程安全读取）

| Backup ID | 含义 | 值域 |
| --- | --- | --- |
| `0x01070b2c` | 静音拍摄（电子快门） | **`2 = 开启（ON）`，`1 = 关闭（OFF）`** |
| `0x002b0022` | 对焦锁音音量 (`BEEP_ID_FORCUSLOCK`) | 参考 `a7r3_shutter_sfx.c` |
| `0x002b002a` | 电子快门提示音音量 (`BEEP_ID_KASHA`) | 参考 `a7r3_shutter_sfx.c` |

### OSAL 队列与物理键码 (`a7r3_input.h`)

- `QID_INPUT_MAIN = 0x007a0020`（实体按键/传感器事件）
- `QID_TP_MAIN = 0x007b0026`（电容触屏原始坐标）

| 常量 | 键值 | 说明 |
| --- | --- | --- |
| `A7R3_KEY_UP` / `DOWN` / `LEFT` / `RIGHT` | `0x003` / `0x030` / `0x015` / `0x1af` | 十字方向键 |
| `A7R3_KEY_ENTER` / `MENU` / `FN` | `0x1ac` / `0x1ab` / `0x7095` | 中央确认键 / MENU 键 / Fn（大类切换） |
| `A7R3_KEY_C1` / `C2` / `C3` / `C4` | `0x0066` / `0x70e7` / `0x70ec` / `0x01f8` | 自定义键 C1/C2/C3/C4(删除键)（竖拍手柄 `0x70dd`/`70ed`/`70ee`） |
| `A7R3_KEY_S1` / `A7R3_KEY_S2` | `0x01f1` / `0x00a7` | 快门半按对焦 (`KEY_TACT_LOCK`) / 快门全按触发 (`KEY_TACT_CAP`) |
| `A7R3_KEY_REMOTE_S1` / `REMOTE_S2` | `0x1a00000d` / `0x1a00000e` | 遥控快门半按 (`KEY_REMOTE_S1`) / 全按 (`KEY_REMOTE_S2`，`table_id=0x1a`) |
| `A7R3_KEY_EV_DIAL1` / `EV_DIAL2` | `0x70d2` / `0x70d3` | 物理曝光补偿拨盘 |
| `A7R3_KEY_EYE_CONTACT` / `FINDER_LCD` | `0x708b` / `0x708f` | EVF 眼传感器 / 取景器屏幕切换 |
| `A7R3_KEY_EVF_OPEN` / `CLOSE` / `PANEL_TILT` | `0x01d5` / `0x01d6` / `0x70ef` | 取景器与翻转屏状态事件 |

---

## 7. `viewUnified2.so` 对焦步进、对焦模式与快门拍摄接口（包围对焦）

| 符号 / 内部辅助函数 | 偏移 (Thumb) | 作用与参数 |
| --- | --- | --- |
| 离散单步近焦（`model/CAMERA` `0xbf`, `Param 0x62e = 0` → `0x6530` `VALUEID_STEP_FOCUS_DIR_NEAR`） | `0x002bc0ed` | `void (*)(void)` |
| 离散单步远焦（`model/CAMERA` `0xbf`, `Param 0x62e = 1` → `0x6530` `VALUEID_STEP_FOCUS_DIR_FAR`） | `0x002bc139` | `void (*)(void)` |
| `CmnViewModelWrpCameraWPHFocusDrive::setFocusWaterHousing` | `0x002e8ded` | `void (*)(int spd, int dir)`（`r0=spd` → `Param 0x162`，`r1=dir` (`0=Near`/`1=Far`) → `Param 0x161` → `model/CAMERA cmd 0x19` → `MSGID_FOCUS_DRIVE_CMD 0x650a` → LIRO `0x4027`） |
| `CmnViewModelWrpCameraFocus::getFocusMode` | `0x003d19ad` | `int (*)(void)`（`1 = MF`） |
| `CmnViewModelWrpCameraFocus::setFocusMode` | `0x003d190d` | `void (*)(int mode)` |
| `CmnViewModelWrpCameraFocus::getFocusDistance` | `0x003d1c25` | `int (*)(void)`（查询 `ModelFocus` `@M00B` `Param 0x10a`） |
| `CmnViewModelWrpStlRecCapture::sircsCapture` | `0x003ce43f` | `void (*)(void)`（设置 `Param 0x265=0`，仅在开启红外遥控接收时有效） |
| `CmnViewModelWrpStlRecCapture::startStillCapture` / `stopCapture` | `0x003ce3f1` / `0x003ce579` | `void (*)(int)`（`startStillCapture(0)` 省略 `Param 0x265` 默认常规快门 `1`；`stopCapture(1/4)` 将 `arg0` 写入 `Param 0x265` 结束本次触发） |
| `CmnViewModelWrpStlRecCapture::StartStillCaptureFromUMRem` | `0x003ce731` | `void (*)(void)`（设置 `Param 0x109=0`, `Param 0x265=4` 触发连拍/遥控风格快门，配合 `stopCapture(4)` 释放） |
| `CmnViewModelWrpStlRecCapture::captureStatus` | `0x003ce6e1` | `int (*)(void)`（`0` = 空闲，非 0 = 拍摄中） |

---

## 8. `libObj.so` / `libmpr.so` 原生连拍组显示接口（包围对焦照片分组）

| 模块 / 符号 | 偏移 / GOT | 作用与签名说明 |
| --- | --- | --- |
| `libObj.so` `.plt[0]` lazy stub | `0x000fc3dc` | 冷启动未首次解析前 `R_ARM_JUMP_SLOT` 的默认初值 |
| `libObj.so` `MprIf::PreRegisterDcfContentSync(..., MPR::CategoryType, ulong, bool*)` GOT | `0x0121b5a8` | 拦截 `ObjStillRecorder` 写卡预注册，强制将第 7/8 实参（`[sp+0x10]=groupType`、`[sp+0x14]=groupId`）改写为同组编号；`MPR::CategoryType::Continuation = 1` |
| `libObj.so` `MprIf::EndContentGrouping(MprIf::EndContentGroupingParam*)` GOT | `0x0121bc9c` | 包围对焦进行期间屏蔽中间自动合组；参数结构体为 3 word：`{ mmgr_id, cat_type, group_id }` |
| `libObj.so` `MprIf::WriteStill(WriteStillParam*, StillInfo*, ulong)` GOT | `0x0121c1dc` | 写卡参数为每槽 `0x40` 字节的 `WriteStillParam` 数组：`+0x0c CategoryType`（`1=CONTINUATION`）、`+0x10 burst_seq`（从 `1` 起）、`+0x14 burst_total`、`+0x18 mmgr_id` |
| `libmpr.so` `MprIf::PreRegisterDcfContentSync(..., MPR::CategoryType, ulong, bool*)` | `0x00882059` (Thumb) | 真实 DCF 预注册入口（透传给 `AviDb::PreRegisterDcfContentSync`） |
| `libmpr.so` `MprIf::EndContentGrouping(MprIf::EndContentGroupingParam*)` | `0x0087caa1` (Thumb) | 包围对焦全序列拍完后，按记录的 `(mpr_if, mmgr_id)` 槽位显式提交结组（支持单卡/双卡同步写卡） |
| `libmpr.so` `MprIf::WriteStill(WriteStillParam*, StillInfo*, ulong)` | `0x0087ca03` (Thumb) | 真实写卡入口（写入 `WriteStillParam` 连拍组序号与总张数） |

---

## 9. H.265 (HEVC) 4K 录制通路（RTOS 编码器 + `libmpr.so` MP4 封装）

实机验证来自**探针路线**（`a7r3_hevc_probe.ko` + `probe_hevc_mpr.so`）：4K XAVC S 录出 H.265 60 Mbps `hvc1` MP4，
电脑可正常播放，机内回放提示「无法显示」。本节记录的**整合路线**（`a7r3_fl4.ko` + `a7r3_hevc_mux.c` + 菜单开关）
已编译通过，尚未上机验证。两条路线都只做加法：默认 H.264 原厂，H.265 是新增可选项。

### RTOS 侧（`av-cam.bin`，基址 `0x635c6000`）

| 项 | 值 | 说明 |
| --- | --- | --- |
| Imola `set_config_param` 调用点 | VA `0x639e2608` / 文件 `0x41c608` | `a7r3_fl4.c` `VID_CFG_VA`，第 5 个视频补丁位 |
| 原函数续跑地址 | `0x41c614` (Thumb) | `video_cfg_orig_trampoline`：`r0 += 0x6e0` 后跳回 |
| 配置结构 | `0x88` 字节 | `+0x08` u16 宽、`+0x0a` u16 高、`+0x14` u32 `stype`、`+0x34` u32 码率行号 |
| `stype` | `4`（XAVC S 4K AVC）→ `0x0e`（HEVC_MP4） | 只改 `stype` 与码率行号，其余字段原样拷贝 |
| 码率行号 | `0x0b`(100M) / `0x0c`(60M) → 强制 `0x0c` | 仅接受 3840x2160 且行号为这两个之一 |
| HEVC 配置行指针 | `enc_obj + 0x7e4` | 为 0 说明固件没有 HEVC 行，回落原始 AVC 配置 |

### 用户态侧（`libmpr.so`）

`a7r3_hevc_mux.c` 只包 `SetRecAttribute` 两个槽（`+0x08` / `+0x0c`），把 `attr[2]` 从 `3`(AVC) 改为 `0x0f`(HEVC)；
VPS/SPS/PPS 三个槽保持原函数，只参与安装前虚表校验。页保护 `RWX → RX` 对称恢复，安装/卸载成对。

### 同步契约（改动时必须保持）

1. 编码侧与封装侧必须同时生效。内核用 `a7r3_hevc_active` 记录「上一次配置是否真的转成 HEVC」，
   用户态经 `A7R3_VID_CMD_HEVC_STATE`(3) 查询，只有为 1 时才改 MP4 属性。
2. `a7r3_video_mod.c` 先装封装钩子，再下发 `A7R3_VID_FLAG_HEVC`；装钩子失败则把选项回落 H.264，同一次下发即按 H.264 生效。
3. 总开关关闭、`reset`、模块卸载都先卸封装钩子再 unhook 内核，避免「编码 AVC / 封装 HEVC」的坏文件。

### 菜单位置

拓展菜单 → 视频增强 → 第 5 项「视频编码」：`PROC_ID_EXT_VID_CODEC 0x7f28`，字符串 `0x7f01026a/6b`，
选项基址 `0x7f0102a0`（2 项：H.264 原厂 / H.265 4K 60M）。`PROC_ID_EXT_MAX` 已随之抬到 `0x7f28`。
需先开启视频增强总开关，否则该选项不生效。

### 已知限制

- 机内回放「无法显示」，电脑播放正常。回放期 `dec_start` 参数里没有宽高，怀疑 VPS/SPS/PPS 未从 `hvcC` 取到，**尚未定位**。
- 播放 proxy 曾出现黑屏卡死，未复现定位。
- 只覆盖原厂 4K XAVC S 100M/60M 两档；其他分辨率或档位不满足转换条件，保持原厂 H.264。
