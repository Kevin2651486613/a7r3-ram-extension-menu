# Sony α7R III (ILCE-7RM3 v3.10) 原生拓展画幅（`4:3` / `1:1` / `2.35:1`）说明

基于纯内存（Pure-RAM）架构在 Sony α7R III（ILCE-7RM3，FW 3.10）上实现机内直出 **`4:3` / `1:1` / `2.35:1`** 三档原生拓展纵横比，**全程零 Flash / NAND 写入**，相机断电重启或拔电池后 100% 恢复原厂状态。

---

## 一、机内直出分辨率一览（RAW & JPEG 原生裁切）

开启拓展画幅后，原厂菜单「纵横比」扩展为 5 档（`3:2` / `16:9` / `4:3` / `1:1` / `2.35:1`），「影像尺寸」自动匹配 18 组新增分辨率（覆盖全画幅与 APS-C 的 L/M/S）：

| 纵横比 | 全画幅 L | 全画幅 M / APS-C L | 全画幅 S / APS-C M | APS-C S |
| :--- | :---: | :---: | :---: | :---: |
| **`2.35:1`** | `7952 × 3384`（27M） | `5168 × 2200`（11M） | `3984 × 1696`（6.8M） | `2592 × 1104`（2.9M） |
| **`1:1`** | `5296 × 5296`（28M） | `3440 × 3440`（12M） | `2656 × 2656`（7.1M） | `1728 × 1728`（3.0M） |
| **`4:3`** | `7072 × 5304`（38M） | `4608 × 3456`（16M） | `3536 × 2652`（9.4M） | `2304 × 1728`（4.0M） |

---

## 二、核心功能特性

- **机内真直出（非后期裁切）**：通过内核纯 RAM 拦截 `BackupRead` 与传感器 `BaseCrop` 参数，直接输出真实分辨率的 ARW（RAW）与 JPG 文件，保留完整 EXIF 尺寸与机内全流程兼容。
- **取景无拉伸 + 底层原生遮幅**：实时取景自动保持真实比例不拉伸，并在 Stella 底层绘制 `2.35:1` / `1:1` 纯黑遮幅（位于 OSD / Fn / 快捷键子菜单下方，拉起 Fn 或自定义纵横比快捷键时遮幅仍正常生效、绝不遮挡菜单）。
- **原厂级全链路 `[2.35:1]` 图标**：在 Stella UI 线程动态通过 `ResourceManager::createImage` + `GraphicsImage::clear` 生成与索尼原厂尺寸像素对齐的 `46×28` 图标，完整覆盖：
  - 主菜单纵横比弹窗（`47×32`）
  - Fn 快捷栏（`76×40`）
  - 自定义快捷键子菜单（`70×60`，选中态自动变为索尼 Alpha 原厂橙红色 `#EE660A`）
  - 实时取景左栏、自动检视、单张回放及连拍组封面（`47×32`，连拍组与单张切换零 1 帧闪跳）
- **回放无拉伸、可放大、连拍组封面正常**：
  - 放宽 `libmpr.so` 全景判定阈值（`1.89:1 → 3.0:1`），`2.35:1` 照片不再被误判为全景而锁定放大，同时保留真全景扫描兼容；
  - 修复仅 RAW / ScreenNail / 主图 / 自动检视过渡帧的解码纵横比，单拍与连拍自动检视过渡无拉伸、无叠影、不软重启；
  - 完整适配横/竖拍 `2.35:1` 与 `1:1` 连拍组叠卡封面边框布局；
  - 即使后续关闭拍摄菜单开关，回放卡内已拍好的 `2.35:1` / `1:1` 照片仍保持正确比例、放大与图标显示。

---

## 三、技术架构与改动模块

1. **内核纯 RAM 拦截（`src/kmod/a7r3_fl4.c`、`a7r3_fl4_stub.c`、`a7r3_aspect43_data.h`、`a7r3_fl4_abi.h`）**
   - 在 `stop_machine` + `on_each_cpu(invalidate_instructions)` 保护下，纯 RAM 拦截 RTOS `BackupRead`、LiveView `BaseCrop` 及自动检视缩放路径；
   - `2.35:1` 复用 `16:9` 管线槽位，`1:1` 复用 `4:3` 管线槽位，使 5 档画幅共存互不干扰，并添加 `_Static_assert` 编译期表长校验。
2. **用户态菜单、图标与回放补丁（`src/modules/a7r3_aspect43.c`、`a7r3_aspect_badges.h`）**
   - 挂钩 `CmnViewSettingNodeStlImageAspectRatio` 与 `CmnViewSettingNodeStillImageSize` 虚表扩展选项；
   - 严格在 UI 线程创建动态图标并绑定 `viewUnified2.so` 空闲 key14 槽位 `0x4d9`；
   - 内联补丁 `libmpr.so`（`exif_GetPanoramaInfo` `0x43b338`、`StillDecoderFilter::SetPlayStillFrameParam_Helper` `0x5628f4`、`PlayStillImage` `0x861068`、`DecodeStillOnMemoryToRegion` `0x86102c`）、`libObj.so`（`SequenceGroupingPlay::ReadBackupData` `0x13e808`、`SequenceCacheAttachGroupingPlay::LoadLayout` `0x17c844`）与 `viewUnified2.so`（`ACT_IconImageSizePb` 更新体 `0x52fb60`，同步查询 `0xd0c` 当前照片真实宽高）。
3. **底层取景遮幅与自动检视过渡护栏（`src/modules/a7r3_frame_mask.c`、`src/core/a7r3_fb.c`、`src/modules/a7r3_pb_focus.c`）**
   - 使用独立底层 Stella 遮幅层 + 自动检视过渡期间仅覆盖透明区域的 VDF 黑边护栏，消除 AfterView → 自动检视 → 回放过渡中的拉伸与叠加残影。

---

## 四、使用方式

1. 按主 [README.md](../README.md) 说明通过纯 RAM 注入加载插件；
2. 按 `MENU` 进入第 7 大类「拓展菜单」第 2 页，开启 **原生画幅拓展（4:3 / 1:1 / 2.35:1）**；
3. 回到原厂拍摄菜单（或 Fn / 自定义纵横比快捷键），即可直接在「纵横比」中选择 `4:3`、`1:1` 或 `2.35:1` 进行拍摄与回放。

---

## 五、测试验证

- **编译检查**：LLVM/Clang 交叉编译（`-Wall -Wextra -Werror`），零未解析外部符号；
- **QEMU 仿真校验**：`verify_v7` 全套自动化 UI 与钩子校验通过；
- **真机实测（Sony ILCE-7RM3 FW 3.10）**：覆盖全部 5 档画幅（`3:2` / `16:9` / `4:3` / `1:1` / `2.35:1`）的取景、Fn/快捷键菜单、仅 RAW 与 JPEG 单拍/连拍、自动检视过渡、回放放大、连拍组封面及跨比例连续翻页验证。
