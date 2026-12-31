# A7R3 persistent-entry loader v1.2（内置）

本目录是 app 随包内置的相机固化入口加载器 v1.2，来自上游仓库
`Kevin2651486613/a7r3-ram-extension-menu` 的 `feat/persistent-entry-flash` 分支
（该分支提交 `8ddcb1b`）。

- 二进制：`a7r3_loader_preload.so`
  - 大小：14,048 B
  - SHA-256：`19ccff5b403ea41a569952867f6a528f809bef187ab9708ec61611df12fd1e6d`
  - 日志会带 `SDK_LDR_VER=v1.2`
- 源码：`a7r3_flash_loader.c`、`a7r3_loader_check.c`、`a7r3_loader_check.h`
- 许可证：GPL-3.0（与上游一致）

## 为什么 app 要内置它

v1.0 加载器（13,776 B，`bdc0cf60...`）不会扩容 `/tmp_bt`：A7R3 冷启动后
`/tmp_bt` 常是 `size=1024k` 的 tmpfs，而 v3.6.x 的 `PLUGIN.SO` 已超过 1 MiB
（例如 v3.6.2 为 1,086,500 B）。一键注入时加载器把插件写入
`/tmp_bt/a7r3_plugin.so` 会在 1,048,576 B 附近失败（`SDK_LDR_WRITE_FAIL`）。

v1.2 在加载前把已挂的 1 MiB `/tmp_bt` 原地 remount 到 16M，再写入
`/tmp_bt/a7r3_plugin.so` 并 dlopen，因此 v3.6.x 插件不再受 1 MiB 限制。

`tools/prepare_runtime.py` 在构建时用本目录的二进制覆盖暂存目录中的
`prebuilt/a7r3_loader_preload.so`，并把 `LIB_SHA`、sidecar 的
`EXPECTED_LOADER_SHA256` 同步为 v1.2 哈希；app 的自动更新白名单不替换
该加载器，避免被上游 main 的旧 v1.0 覆盖。
