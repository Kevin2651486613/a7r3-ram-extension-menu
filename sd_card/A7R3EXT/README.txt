A7R3 固化入口 SD 卡部署说明
=============================

1. 将本目录下的 A7R3EXT/ 和 LUT/ 两个文件夹完整复制到 SD 卡根目录。
2. 目录结构示例（以相机卡1/卡2根目录为准）：
   - A7R3EXT/PLUGIN.SO   拓展菜单主插件 (由 /etc/A7R3PRE.SO 在 EXEC 触发后加载)
   - A7R3EXT/FL4.KO      LUT / B门14bit / 原生4:3 内核模块
   - A7R3EXT/LUT_PRB.KO  内核符号只读安全探针
   - A7R3EXT/DUALHUD.BIN 水平仪与直方图同显载荷（如有生成）
   - LUT/*.zplook / .bin 滤镜风格包

3. 如需使用自定义电子快门音效，请在 SD 卡根目录新建 SHUTTER_SFX/ 并放入 PCM WAV。
4. 插入存储卡后正常开机，按机身快捷键（或对应触发键）即可加载拓展菜单，
   屏幕中央出现 "EXT LOADED" 提示后按 MENU -> 第 7 大类使用。
