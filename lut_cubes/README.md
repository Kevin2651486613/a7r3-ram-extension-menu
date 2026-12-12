# 自定义 `.cube` LUT 放置目录

把你下载或导出的 **3D `.cube` 文件**直接放进这个目录即可，不用改命令参数，最多支持一次打包 **64 个** `.cube` 到同一个 `.zplook` 风格包中。

## 1. 源色彩空间怎么指定（二选一，都支持自动识别）

- **最省事（自动识别文件名）**：直接把 `.cube` 放进 `lut_cubes/` 根目录：
  - 文件名包含 `slog3` / `s-log3` / `s_log3` / `sl3` → 自动按 **S-Log3** 输入拟合
  - 文件名包含 `slog2` / `s-log2` / `s_log2` / `sl2` → 自动按 **S-Log2** 输入拟合
  - 文件名包含 `hlg` → 自动按 **HLG** 输入拟合
  - 其余文件名 → 自动按 **创意风格 / 标准 (Rec.709 / sRGB)** 拟合
- **按子目录分类（优先级高于文件名）**：如果文件名里没有写前缀，也可以建下面 4 个子目录分别丢进去：
  - `lut_cubes/std/`（常规创意风格 / Rec.709 LUT）
  - `lut_cubes/slog2/`（S-Log2 还原或风格 LUT）
  - `lut_cubes/slog3/`（S-Log3 还原或风格 LUT）
  - `lut_cubes/hlg/`（HLG 还原或风格 LUT）

## 2. 一键转换打包

- **Windows 用户**：直接双击仓库根目录的 **`打包自定义LUT.bat`**
- **命令行 / Mac / Linux / Agent**：
  ```bash
  python tools/cube_to_zplook.py
  ```

## 3. 输出位置与拷卡使用

1. 生成的合集包固定输出到 **`build/custom-cubes.zplook`**；如果仓库里已经有 `sd_card/LUT/`，脚本会自动同步一份到 **`sd_card/LUT/custom-cubes.zplook`**。
2. 把 `.zplook` 复制到相机 SD 卡根目录下的 **`/LUT/`**（例如 `X:\LUT\custom-cubes.zplook`）。
3. 在相机打开 **MENU -> 第 7 大类「拓展菜单」**：
   - 第 2 页点击 **「刷新SD卡LUT包」**，然后在 **「切换 LUT 包」** 中切到 `custom-cubes`；
   - 如果包含 S-Log2 / S-Log3 / HLG 还原包，记得在 **第 3 页 -> LUT 参数与浮窗 ->「影调模式/PP叠加」** 选择 **「全PP+Log直出」**。

> 注意：本目录内的 `.cube` / `.zplook` 文件已被 `.gitignore` 忽略，不会被 `git commit` 提交。
