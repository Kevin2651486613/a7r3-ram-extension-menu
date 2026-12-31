# 错误上报接口指导书（v1）

适用：A7R3 一键固化器桌面端「出错自动上报」+ 官网后台查看
指导书版本：1.0（2026-12-30）
用途：交给 WorkBuddy 实现官网后台接口与管理页面；桌面端按第 6 节接入。

## 实现状态（2026-12-30 更新）

- **已落地**：错误上报已并入现有 **A7R3 LUT 仓库** 应用（复用域名、SQLite、管理员账号与登录会话），不再单独部署；原独立的「A7R3 错误上报」应用已下线。生产上传 `POST {api_base}/api/v1/error-reports` 已实测返回 201/200。
- **实际接入串**：`api_base = https://a7r3-lut-repo.app.workbuddy.host/?sharecode=LR7RR62PQS&x=https%3A%2F%2Fa7r3-lut-repo.app.workbuddy.host%7CLR7RR62PQS:`；`X-App-Key` 为上报服务的接入密钥，**不随仓库提交**，构建/运行时通过环境变量 `A7R3_ERROR_REPORT_INGEST_KEY` 注入（未设置时自动上报自动关闭，应用其它功能不受影响）；`api_base` 可用 `A7R3_ERROR_REPORT_URL` 覆盖。
- **与下文设计的差异**：管理员登录沿用 LUT 仓库现有 `POST /api/v1/auth/login`（`{identifier, password}`）+ 同源 HttpOnly Cookie，不使用独立 Bearer token（WorkBuddy 网关会改写 `Authorization`）；管理写操作须带 `X-Requested-With: lut-repo`；登出沿用 `/api/v1/auth/logout`。
- **IP 规则（已实测）**：WorkBuddy 网关以 127.0.0.1 连接应用并追加 `X-Forwarded-For`；应用仅在可信代理对端时读取 XFF，取**最右侧非可信地址**（客户端伪造的首段被忽略），无可用 XFF 时回退 `X-Real-IP`，否则用 socket 对端；记入 `server.client_ip`（并保存加盐 `ip_hash`、`via_proxy`）。`X-Real-IP` 实测为网关内网地址，不作为客户端 IP。管理后台列表/详情展示真实出口 IP。
- **管理员后台**：`https://a7r3-lut-repo.app.workbuddy.host/admin/errors?sharecode=LR7RR62PQS`（从 LUT 后台右上角「错误上报 ↗」进入）；管理员账号与 LUT 仓库复用，密码等敏感信息不写入本规范与桌面端。
- **桌面端**：v0.3.6 已实现自动采集（错误/traceback/最近日志、电脑/Windows 信息、相机型号/固件/USB/驱动、SD 卡上下文）、脱敏、指纹去重、本地队列异步上传与「资源包」页开关；IP 由服务端记录，客户端不上报管理员凭证。
- 其他限流/保留期/错误码与正文一致；详细交付记录见工作区 `错误上报_交付信息.md`。

> 目标：用户使用软件遇到报错时，软件自动把**最重要的错误信息和日志**，连同电脑设备信息、Windows 版本与计算机名、相机设备与固件版本，以及服务端记录的客户端 IP，一起上传到官网；你在后台能按时间、版本、错误类型、状态查看和筛选，并能把问题标成“已处理 / 忽略”。
> 原则：只收集排查所需信息；**不上传照片、LUT 内容、密码/token**；路径中的用户名和 URL 中的 sharecode 自动脱敏；主机名、电脑型号、CPU/内存、相机型号/固件/序列号、IP 等设备信息按第 2、7 节明确采集；上传失败不能影响软件原有流程。

---

## 1. 部署位置与接入总览

- 建议把后端和管理页面部署在**现有官网同一个站点**（`https://a7r3-sd-installer.app.workbuddy.host/`，分享码 `4VIEKVV7UV`），复用现有站点/网关的部署方式。
- 桌面端上传接口：
  - `POST {api_base}/api/v1/error-reports`
  - 其中 `api_base` 是**桌面端最终可访问的基地址**，定义与 LUT 仓库客户端一致：直接做字符串拼接 `api_base + "/api/v1/error-reports"` 必须是可访问 URL。
  - 如果官网网关要求 `sharecode`（和 LUT 仓库一样的 `sharecode` + `x` 形式），`api_base` 可能长这样（末尾带 `:`，**不要**在末尾再加 `/`）：
    ```text
    https://a7r3-sd-installer.app.workbuddy.host/?sharecode=4VIEKVV7UV&x=https%3A%2F%2Fa7r3-sd-installer.app.workbuddy.host%7C4VIEKVV7UV:
    ```
    这时桌面端最终请求的 URL 就是在这个字符串后面直接接 `/api/v1/error-reports`。
  - **必须实际验证**：用桌面端同款 URL 或 curl 验证网关能正确转发到 API（不要只验证不带 sharecode 的本地地址）。如果网关不支持这种拼接，就提供一个不需要 sharecode 的直接 API 基地址，例如 `https://a7r3-sd-installer.app.workbuddy.host/api`。
- 认证分两层：
  1. **桌面端上传**：用公开的 `X-App-Key`（写入桌面端，只是防随机垃圾请求，不视为保密凭证）+ 每个安装实例随机生成的 `install_id`，主要靠限流、大小限制、字段校验防护。
  2. **管理后台**：必须登录！后台接口只允许管理员访问，未登录返回 `401`；不要让任何 `GET /api/v1/error-reports` 公开可读。
- 管理页面建议放在同一站点的 `/admin/errors`（或现有后台的“错误上报”菜单）。管理员可复用 LUT 仓库后台的账号体系；如果不能复用，新建独立管理员账号，交付时提供一个测试账号，不要在页面里写死密码。

---

## 2. 上报数据格式（schema_version = 1）

统一用 **UTF-8 JSON**，字段名小写蛇形。未知字段服务端忽略（兼容未来版本）。单次请求 body 最大 **512 KiB（524,288 字节，未压缩）**；v1 只接受未压缩 JSON（`Content-Type: application/json`），不上传二进制附件。

### 2.1 顶层结构

```json
{
  "schema_version": 1,
  "report_id": "8f0a8d5e-1f2b-4a5e-9c3d-2b7e6f4a1c90",
  "created_at": "2026-12-30T00:35:12+08:00",
  "app": {
    "name": "A7R3-SD-Installer",
    "version": "0.3.6",
    "channel": "release",
    "install_id": "c1b2d3e4-5f60-4718-9a8b-7c6d5e4f3a2b",
    "session_id": "9a8b7c6d-5e4f-4321-8b9a-0f1e2d3c4b5a",
    "uptime_sec": 42,
    "frozen": true,
    "python": "3.13.12",
    "qt": "6.9.0"
  },
  "machine": {
    "os_name": "Windows 11",
    "os_version": "10.0.22631",
    "os_build": "22631.4460",
    "os_edition": "Professional",
    "architecture": "AMD64",
    "hostname": "DESKTOP-7K2M9Q",
    "manufacturer": "LENOVO",
    "model": "20XW00ABCD",
    "cpu": "Intel(R) Core(TM) i7-1165G7 @ 2.80GHz",
    "cpu_cores": 8,
    "total_ram_mb": 16384,
    "system_drive_free_mb": 123456,
    "screen": "1920x1080 @ 100%",
    "locale": "zh-CN",
    "timezone": "Asia/Shanghai",
    "admin": true
  },
  "camera": {
    "connected": true,
    "model": "ILCE-7RM3",
    "firmware": "v3.10",
    "build": "37113_08.2019110603",
    "serial": "S01-1234567",
    "usb_pid": "0336",
    "usb_mode": "service",
    "driver": "libusb0"
  },
  "error": {
    "kind": "camera_operation_failed",
    "severity": "error",
    "component": "camera_worker",
    "stage": "camera_install_backup_upload",
    "code": "CAMERA_TIMEOUT",
    "type": "TimeoutError",
    "message": "Service terminal command timed out after 60s (cmd=': > /tmp_bt/nf10h')",
    "user_facing_title": "相机操作失败（退出码 1）：相机临时内存不可写（/tmp_bt 未就绪）",
    "traceback": "Traceback (most recent call last):\n  ...\nTimeoutError: ...",
    "fingerprint": "sha256:5d4f0c1b..."
  },
  "context": {
    "view": "camera",
    "action": "persistent_entry.install",
    "memory_plugin_version": "3.4",
    "upstream": {
      "main_commit": "0586279",
      "last_checked_at": "2026-12-30T00:34:50+08:00",
      "last_error": ""
    },
    "sd": { "target_kind": "removable", "free_bytes": 64000000000, "payload_version": "内存注入插件 v3.4（上游 Release v3.4）" }
  },
  "logs": {
    "source": "app.log + worker stderr",
    "truncated": true,
    "line_count": 240,
    "text": "2026-12-30 00:35:01 [INFO] ...\n2026-12-30 00:35:09 [ERROR] ...\n"
  }
}
```

### 2.2 字段约定

| 字段 | 必填 | 类型/长度 | 说明 |
|---|---|---|---|
| `schema_version` | 是 | 整数，必须为 `1` | 当前只接受 1；其他返回 `400 unsupported_schema_version` |
| `report_id` | 是 | UUID 字符串，36 字符 | 桌面端生成；**服务端唯一键**，用于幂等去重 |
| `created_at` | 是 | ISO 8601，带时区 | 桌面端错误发生时间；服务端统一转 UTC 存储 |
| `app.name` | 是 | ≤ 64 | 固定 `A7R3-SD-Installer` |
| `app.version` | 是 | ≤ 32 | 例如 `0.3.5` |
| `app.channel` | 否 | ≤ 16 | `release` / `dev` |
| `app.install_id` | 是 | UUID | 每次安装随机生成并保存在 `%LOCALAPPDATA%\A7R3SDTool\error_reports\install_id.txt`；**不是硬件 ID**，卸载/换数据目录会变 |
| `app.session_id` | 否 | UUID | 每次启动随机生成 |
| `app.uptime_sec` | 否 | 整数 | 本次启动后的运行秒数 |
| `app.frozen` | 否 | 布尔 | 是否单文件发布版 |
| `app.python` / `app.qt` | 否 | ≤ 32 | Python / Qt 运行时版本，例如 `3.13.12` / `6.9.0` |
| `machine` | 是 | 对象 ≤ 8 KiB | 电脑设备信息；取不到值时字段写 `"unknown"` / `0`，但对象本身必须存在 |
| `machine.os_name` | 是 | ≤ 64 | Windows 名称，例如 `Windows 11` |
| `machine.os_version` | 是 | ≤ 64 | Windows 版本/内部版本，例如 `10.0.22631` |
| `machine.architecture` | 是 | ≤ 16 | `AMD64` / `ARM64` / `x86` |
| `machine.os_build` | 否 | ≤ 64 | UBR/补丁构建号，例如 `22631.4460` |
| `machine.os_edition` | 否 | ≤ 64 | 家庭版/专业版等 |
| `machine.hostname` | 否 | ≤ 128 | Windows 计算机名（用于定位同一台机器；已在隐私说明中告知） |
| `machine.manufacturer` / `machine.model` | 否 | ≤ 128 | 电脑厂商 / 型号（来自系统固件，不是硬件序列号） |
| `machine.cpu` | 否 | ≤ 160 | 处理器名称 |
| `machine.cpu_cores` | 否 | 整数 | 核心数 |
| `machine.total_ram_mb` | 否 | 整数 | 物理内存总量（MB） |
| `machine.system_drive_free_mb` | 否 | 整数 | 系统盘剩余空间（MB） |
| `machine.screen` | 否 | ≤ 32 | 分辨率与缩放，例如 `1920x1080 @ 100%` |
| `machine.locale` / `machine.timezone` | 否 | ≤ 32 | 语言区域 / 时区，例如 `zh-CN` / `Asia/Shanghai` |
| `machine.admin` | 否 | 布尔 | 本次是否以管理员身份运行 |
| `camera` | 否 | 对象 ≤ 4 KiB | 相机设备信息；相机未连接时也尽量填入已知的 `model`/`firmware`，未知字段留空或 `"unknown"` |
| `camera.connected` | 否 | 布尔 | 上报时相机是否已连接 |
| `camera.model` | 否 | ≤ 64 | 相机型号，例如 `ILCE-7RM3` |
| `camera.firmware` | 否 | ≤ 64 | 相机固件，例如 `v3.10`；未知写 `unknown` |
| `camera.build` | 否 | ≤ 128 | 固件/版本构建字符串，例如 `37113_08.2019110603` |
| `camera.serial` | 否 | ≤ 64 | 相机序列号（能读取时才上报；用于定位同机身的问题） |
| `camera.usb_pid` | 否 | ≤ 16 | USB PID，例如 `0336`（Service Mode）/ `0BFF`（MSC） |
| `camera.usb_mode` | 否 | ≤ 16 | `msc` / `service` / `unknown` |
| `camera.driver` | 否 | ≤ 64 | 当前驱动，例如 `libusb0` / `USBSTOR` / `none` |
| `error.kind` | 是 | ≤ 64 | 建议枚举见下表；未知值也接受并原样保存 |
| `error.severity` | 否 | `fatal` / `error` / `warning` | 默认 `error` |
| `error.component` | 否 | ≤ 64 | `gui` / `sd_manager` / `camera_worker` / `lut_worker` / `upstream_updater` / `release_manager` / `app_updater` / `unknown` |
| `error.stage` | 否 | ≤ 64 | 出错的子步骤，例如 `camera_install_backup_upload`、`sd_install_commit` |
| `error.code` | 否 | ≤ 64 | 程序内部错误码，可为空 |
| `error.type` | 否 | ≤ 128 | 异常类名，例如 `TimeoutError`、`OSError` |
| `error.message` | 是 | ≤ 2000 | 错误主信息（已脱敏）；允许为空字符串但不建议 |
| `error.user_facing_title` | 否 | ≤ 500 | 用户看到的标题/提示摘要，便于按用户体验归类 |
| `error.traceback` | 否 | ≤ 16384 | Python traceback；没有则传空字符串 |
| `error.fingerprint` | 否 | ≤ 80 | 建议 `sha256:` + 十六进制；桌面端按“异常类型+组件+首帧/消息归一化”计算；服务端可自己重算或留空 |
| `context` | 否 | JSON 对象 ≤ 32 KiB | 业务上下文；键见下方，**不得包含密钥、token、sharecode、照片或 LUT 内容** |
| `logs` | 是 | 对象 | 见下 |
| `logs.text` | 是 | ≤ 65536 字符 | 脱敏后的最近日志尾部（最多 500 行）；可以为空字符串 |
| `logs.truncated` | 否 | 布尔 | 是否因长度截断 |
| `logs.line_count` | 否 | 整数 | 实际发送行数 |
| `logs.source` | 否 | ≤ 64 | 日志来源说明 |

**`error.kind` 建议值**（桌面端按此发送；服务端按字符串存）：

| kind | 触发场景 |
|---|---|
| `unhandled_exception` | 未捕获异常（GUI 主线程、后台线程 `excepthook`、启动异常） |
| `camera_operation_failed` | 相机操作返回失败（备份、入口写入、回滚、状态检查等） |
| `camera_worker_crashed` | 相机工作器进程异常退出/无响应 |
| `sd_install_failed` | 写 SD 卡失败或回退 |
| `sd_rollback_failed` | 备份回滚失败 |
| `lut_conversion_failed` | LUT 转换失败 |
| `upstream_update_failed` | 上游 `main` 自动更新检查/应用失败 |
| `release_apply_failed` | 内存注入插件 Release 下载/应用失败 |
| `app_update_failed` | 软件自更新检查/下载失败 |
| `other_error` | 其他错误 |

`context` 推荐键（均可选、程序按需添加）：`view`（当前页面）、`action`（操作名）、`memory_plugin_version`、`upstream{main_commit,last_checked_at,last_error}`、`sd{target_kind,drive,filesystem,capacity_bytes,free_bytes,payload_version}`、`last_steps`（最近几步操作名数组）。电脑/Windows 信息放 `machine`，相机信息放 `camera`；**不要**放 `CONFIG.CFG` 内容、照片/LUT 内容、Wi‑Fi 密码、账号密码、token、sharecode。

**IP 地址**：客户端不填 IP（客户端无法可靠得知公网出口 IP）。**服务端在接收 `POST /api/v1/error-reports` 时记录真实来源 IP**（记入 `server.client_ip`，同时可存 `ip_hash` 供去重/防刷），管理后台详情与列表必须展示；具体取值规则见 3.3 与第 7 节。

---

## 3. 上传接口（桌面端调用）

### 3.1 请求

```http
POST {api_base}/api/v1/error-reports
Content-Type: application/json; charset=utf-8
X-App-Key: <INGEST_KEY>
User-Agent: A7R3-SD-Installer/0.3.6 (Windows 11)
Accept: application/json
```

Body 为第 2 节的 JSON。`report_id` 同时作为幂等键；不需要额外的 `Idempotency-Key`，但若客户端带了也请忽略而非报错。不要依赖 Cookie（桌面端不保存管理员会话）。

### 3.2 响应

成功（建议 `201 Created`；客户端把任何 2xx 且 `ok !== false` 视为成功）：

```json
{
  "ok": true,
  "report_id": "8f0a8d5e-1f2b-4a5e-9c3d-2b7e6f4a1c90",
  "received_at": "2026-12-29T16:35:12.345Z",
  "deduplicated": false
}
```

同一个 `report_id` 再次上传：**返回 `200 OK`**、`deduplicated: true`，不新增记录（可把服务端 `duplicate_count` +1，用于排查客户端重试）。客户端会把它视为成功并删除本地队列。

错误统一格式（HTTP 状态码 + JSON）：

```json
{ "ok": false, "error": { "code": "invalid_payload", "message": "error.message is required" } }
```

| HTTP | error.code | 场景 | 客户端行为 |
|---:|---|---|---|
| 400 | `invalid_payload` / `invalid_json` / `unsupported_schema_version` | 字段缺失/格式错误/版本不支持 | 记录本地原因，不再重试（避免死循环） |
| 401 | `invalid_app_key` | `X-App-Key` 缺失或错误 | 记录原因，不重试；交付验收时首先排除 |
| 413 | `payload_too_large` | 超过 512 KiB | 记录原因，不重试（客户端平时会先截断日志） |
| 429 | `rate_limited` | 触发限流 | 按 `Retry-After` 秒数保留队列，稍后重试 |
| 500 / 502 / 503 | `temporary_error` | 服务端临时故障 | 保留队列，指数退避重试（30s / 5min / 30min） |

限流建议（可按实际调整，但要防止被刷）：

- 每个 `install_id`：最多 **20 条/小时、100 条/天**；
- 每个来源 IP：最多 **120 条/小时**；
- 登录失败：每账号/IP **10 次/15 分钟**；
- 触发限流返回 `429`，并带响应头 `Retry-After: <秒>`。

幂等与校验实现建议：先解析 JSON 校验必填/长度，再查 `report_id` 是否已存在；存在直接返回 200；不存在则入库并返回 201。所有时间入库前转 UTC；字符串长度按字符数限制并拒绝超长。**不要**把原始请求再转发到别的第三方服务。

### 3.3 服务端必须记录的 IP 与请求元信息

- 在 `POST /api/v1/error-reports` 接收请求时，服务端记录**真实客户端 IP** 并随报告入库（`server.client_ip`，IPv4 或 IPv6 字符串）；同时生成 `server.ip_hash = "sha256:" + sha256(client_ip + 服务端随机盐)` 供限流/去重。
- 取 IP 的规则：仅当直接对端是**可信代理/WorkBuddy 网关**时，才读取 `X-Forwarded-For`（通常取第一个地址）或 `X-Real-IP`；否则使用 socket 对端地址。**不能无条件相信**任意客户端自带的 `X-Forwarded-For`。请 WorkBuddy 在交付时说明网关注入的是哪个头。
- 同时保存 `server.received_at`（UTC）、`server.user_agent`、`server.request_id`（服务端生成/透传均可）、`server.via_proxy`（布尔，可选）。
- 管理后台**列表和详情都必须显示 `client_ip`**；列表支持按 IP 搜索/筛选（可选但推荐：`?client_ip=203.0.113.25` 或 `q` 同时匹配 IP）。
- 客户端不允许自报公网 IP（不可靠）；客户端不传 IP 字段。IP 只在服务端接收时落库。

---

## 4. 管理后台接口（管理员查看）

管理端与官网同源，推荐用 `HttpOnly + Secure + SameSite=Lax` 的会话 Cookie（同源页面自动携带），同时为了 curl/自动化测试也允许 `Authorization: Bearer <token>`。任选一种实现，但必须：未认证返回 401、非管理员返回 403、登录/接口都限流、密码只存哈希（如 scrypt/Argon2/bcrypt）。下面给出完整推荐契约：

### 4.1 登录 / 登出

```http
POST {api_base}/api/v1/admin/login
Content-Type: application/json

{ "email": "admin@your-domain", "password": "..." }
```

响应：

```json
{ "ok": true, "token": "<opaque-random>", "expires_at": "2026-12-30T12:00:00Z", "role": "admin" }
```

同时可设置 HttpOnly Cookie。`token` 服务端只存哈希，默认 12 小时过期。`POST /api/v1/admin/logout` 撤销当前 token/Cookie，返回 `{"ok":true}`。

### 4.2 列表 / 筛选 / 分页

```http
GET {api_base}/api/v1/admin/error-reports?status=new&app_version=0.3.6&kind=camera_operation_failed&q=Timeout&from=2026-12-23&to=2026-12-30&page=1&page_size=50&sort=received_at_desc
Authorization: Bearer <token>
```

查询参数（全部可选）：`status`（`new|triaged|resolved|ignored`）、`app_version`、`kind`、`component`、`q`（在 message / user_facing_title / type / report_id / hostname / client_ip 中模糊搜索）、`client_ip`、`from` / `to`（按创建时间，含/不含边界可自行约定但需一致）、`page`（从 1 开始）、`page_size`（1–100，默认 50）、`sort`（`received_at_desc` 默认 / `received_at_asc`）。

响应：

```json
{
  "ok": true,
  "total": 42,
  "page": 1,
  "page_size": 50,
  "items": [
    {
      "report_id": "8f0a8d5e-1f2b-4a5e-9c3d-2b7e6f4a1c90",
      "created_at": "2026-12-30T00:35:12+08:00",
      "received_at": "2026-12-29T16:35:12Z",
      "app_version": "0.3.6",
      "os": "Windows 11 10.0.22631 (AMD64)",
      "hostname": "DESKTOP-7K2M9Q",
      "client_ip": "203.0.113.25",
      "camera": { "model": "ILCE-7RM3", "firmware": "v3.10" },
      "kind": "camera_operation_failed",
      "severity": "error",
      "component": "camera_worker",
      "type": "TimeoutError",
      "message": "Service terminal command timed out after 60s ...",
      "user_facing_title": "相机操作失败（退出码 1）：...",
      "fingerprint": "sha256:5d4f0c1b...",
      "status": "new",
      "admin_note": "",
      "duplicate_count": 1
    }
  ]
}
```

列表里的 `message` 可截断到 300 字符展示，完整内容放详情接口。

### 4.3 详情

```http
GET {api_base}/api/v1/admin/error-reports/{report_id}
Authorization: Bearer <token>
```

```json
{
  "ok": true,
  "report": {
    "schema_version": 1,
    "report_id": "8f0a8d5e-1f2b-4a5e-9c3d-2b7e6f4a1c90",
    "created_at": "2026-12-30T00:35:12+08:00",
    "app": { "...": "同上传字段，完整保留" },
    "machine": { "...": "同上传字段，完整保留（Windows 版本、主机名、电脑型号、CPU、内存等）" },
    "camera": { "...": "同上传字段，完整保留（型号、固件、build、序列号、USB PID/模式、驱动）" },
    "error": { "...": "同上传字段，完整保留" },
    "context": { "...": "原样保留" },
    "logs": { "...": "原样保留" },
    "server": {
      "received_at": "2026-12-29T16:35:12Z",
      "status": "new",
      "admin_note": "",
      "resolved_at": null,
      "duplicate_count": 1,
      "client_ip": "203.0.113.25",
      "ip_hash": "sha256:...",
      "user_agent": "A7R3-SD-Installer/0.3.6",
      "via_proxy": true
    }
  }
}
```

`logs.text` 与 `traceback` 必须按纯文本展示（**不能把用户上传内容当 HTML 插入页面**；用 `textContent` 或等价方式，避免存储型 XSS）。建议详情页提供“复制日志”和“下载 `report_id.txt`”按钮。详情页需显著展示：`server.client_ip`、`machine`（Windows 版本/构建/主机名/型号/CPU/内存/分辨率/管理员）、`camera`（型号/固件/build/序列号/USB PID/驱动）、`app.version`、`error.kind`、`error.message`、`fingerprint`。

### 4.4 更新状态 / 备注

```http
PATCH {api_base}/api/v1/admin/error-reports/{report_id}
Authorization: Bearer <token>
Content-Type: application/json

{ "status": "triaged", "admin_note": "已确认为蓝牙关闭导致 /tmp_bt 未挂载，已发布 0.3.4" }
```

`status` 枚举：`new`（新上报）、`triaged`（已确认/处理中）、`resolved`（已解决）、`ignored`（忽略）。只更新传入的字段；设为 `resolved` 时写入 `resolved_at`（UTC ISO8601），改回其他状态时清空。返回 `{"ok": true, "report": { ...updated report... }}`。备注长度 ≤ 2000 字符。

### 4.5 可选但推荐：删除、统计

- `DELETE {api_base}/api/v1/admin/error-reports/{report_id}` → `{"ok": true, "deleted": true}`（仅管理员；用于隐私删除请求）。
- `GET {api_base}/api/v1/admin/error-reports/stats?days=7` → `{"ok":true,"days":7,"total":123,"by_status":{"new":80,...},"by_version":[{"app_version":"0.3.6","count":40}],"by_day":[{"day":"2026-12-30","count":12}],"top_fingerprints":[{"fingerprint":"...","message":"...","count":9}]}`。
- 可选 `GET .../export.csv`（带当前筛选条件导出）——不是首版必需。

---

## 5. 存储设计建议（SQLite / Postgres 均可）

```sql
CREATE TABLE error_reports (
  id              INTEGER PRIMARY KEY AUTOINCREMENT,
  report_id       TEXT NOT NULL UNIQUE,
  schema_version  INTEGER NOT NULL DEFAULT 1,
  created_at      TEXT NOT NULL,            -- 客户端时间，统一转 UTC ISO8601 存
  received_at     TEXT NOT NULL,            -- 服务端时间 UTC
  app_name        TEXT,
  app_version     TEXT,
  channel         TEXT,
  install_id      TEXT,
  session_id      TEXT,
  os_name         TEXT,
  os_version      TEXT,
  os_build        TEXT,
  os_edition      TEXT,
  architecture    TEXT,
  hostname        TEXT,
  manufacturer    TEXT,
  machine_model   TEXT,
  cpu             TEXT,
  total_ram_mb    INTEGER,
  locale          TEXT,
  timezone        TEXT,
  is_admin        INTEGER DEFAULT 0,
  camera_model    TEXT,
  camera_firmware TEXT,
  camera_serial   TEXT,
  camera_usb_pid  TEXT,
  machine_json    TEXT,
  camera_json     TEXT,
  kind            TEXT,
  severity        TEXT DEFAULT 'error',
  component       TEXT,
  stage           TEXT,
  error_code      TEXT,
  error_type      TEXT,
  message         TEXT,
  user_facing_title TEXT,
  traceback       TEXT,
  fingerprint     TEXT,
  context_json    TEXT,                     -- 原始 context JSON 字符串
  logs_text       TEXT,
  logs_truncated  INTEGER DEFAULT 0,
  logs_line_count INTEGER DEFAULT 0,
  logs_source     TEXT,
  raw_json        TEXT,                     -- 原始请求（脱敏后/或原样）用于追溯，可选
  status          TEXT NOT NULL DEFAULT 'new',
  admin_note      TEXT DEFAULT '',
  resolved_at     TEXT,
  duplicate_count INTEGER NOT NULL DEFAULT 1,
  client_ip       TEXT,
  ip_hash         TEXT,
  user_agent      TEXT,
  via_proxy       INTEGER DEFAULT 0
);
CREATE INDEX idx_er_received   ON error_reports(received_at);
CREATE INDEX idx_er_status     ON error_reports(status);
CREATE INDEX idx_er_version    ON error_reports(app_version);
CREATE INDEX idx_er_kind       ON error_reports(kind);
CREATE INDEX idx_er_fp         ON error_reports(fingerprint);
CREATE INDEX idx_er_install    ON error_reports(install_id);
CREATE INDEX idx_er_client_ip  ON error_reports(client_ip);
```

- 数据保留默认 **90 天**；可配置清理任务每天删除超期记录；`ignored` 可按策略缩短（例如 30 天）。管理页显示保留期限。
- **`client_ip` 明文入库并在管理后台展示**（按需求明确记录 IP）；`ip_hash = sha256(ip + 服务端随机盐)` 可与 `client_ip` 并存用于限流/去重。请勿把 IP 返回给任何公开接口。
- `machine_json` / `camera_json` 存原始完整对象；`os_name`、`hostname`、`camera_model` 等冗余列用于列表展示和筛选，可由入库时解析填充。
- 预留 `status`、`admin_note` 字段给管理后台；不要在前端暴露 `raw_json` 以外的内部字段。
- 若后续要按指纹聚合，可在查询时 `GROUP BY fingerprint`（首版不必预先实现）。

---

## 6. 桌面端接入约定（我方实现；WorkBuddy 不需要写客户端）

### 6.1 地址和配置

桌面端新增：

- `runtime.ERROR_REPORT_URL`（或环境变量 `A7R3_ERROR_REPORT_URL` 覆盖）：即第 1 节 `api_base`。**没有配置时不上报、不报错**。
- `runtime.ERROR_REPORT_INGEST_KEY`（或环境变量 `A7R3_ERROR_REPORT_INGEST_KEY`）：对应 `X-App-Key`。
- WorkBuddy 交付后，把最终 `api_base` 和 `INGEST_KEY` 回填到桌面端，走软件自更新发布新版本；旧版客户端不会自动具备上报能力。

### 6.2 何时上报

- 自动上报（默认开启，可在设置中关闭）：
  - 未捕获异常：`unhandled_exception`（GUI 主线程/后台线程/工作线程 `excepthook`）；崩溃则在启动时补传队列。
  - 用户可见的操作失败：相机操作失败/工作器崩溃、SD 卡写入或回滚失败、LUT 转换失败、上游/软件更新失败、内存注入插件 Release 应用失败。
- **不上报**：用户取消、普通校验提示（如“未选择存储卡”“磁盘空间不足”且无异常）、用户主动关闭功能；避免产生噪音。
- 同一 `fingerprint` 在 10 分钟内只自动上报 1 次；单次启动最多 10 条。
- 上报时先写本地队列，再由后台线程发送；**绝对不能阻塞界面或相机/闪存流程**，发送失败也不弹窗打扰用户（仅写 app.log）。

### 6.3 本地队列与重试

- 目录：`%LOCALAPPDATA%\A7R3SDTool\error_reports\pending\`，每条报告保存为 `<report_id>.json`；发送成功后删除；最多保留 20 条 / 7 天，超过时丢最旧的。
- `install_id.txt`：首次生成 UUID v4 并保存，之后不变；不采电脑硬件序列号。
- 超时：连接 5 秒、读取 10 秒；总尝试最多 3 次（30 秒 / 5 分钟 / 30 分钟退避）；启动后静默补发一次；收到 2xx 删除；4xx 除 429 外不再重试；429 按 `Retry-After`。
- 失败仅写 app.log，不弹窗、不改变当前页面状态；日志中不要把 `INGEST_KEY` 打印出来。

### 6.4 字段采集与脱敏

- `logs.text`：读取 `%LOCALAPPDATA%\A7R3SDTool\logs\app.log` 最后 200 行 + 当前错误对应的 worker 输出/traceback 最后 200 行，合并后最多 500 行 / 65,536 字符，超过截断并设 `truncated=true`。
- `error.message` / `traceback`：Python 异常类名、消息、traceback；非异常操作失败时 `type` 可填 `OperationFailed`。
- `context`：只放白名单字段（见 2.2），不要整段 dump QSettings/环境变量。
- `machine`（电脑设备信息，必收集并随报告上传）：Windows 名称/版本/构建号/版本类型（家庭版/专业版）、架构（AMD64/ARM64）、计算机名 `hostname`、电脑厂商/型号（主板/整机，不采集硬件序列号）、CPU 名称与核心数、物理内存总量、系统盘剩余空间、屏幕分辨率与缩放、系统语言区域、时区、是否管理员运行。取不到的字段写 `unknown` / `0`，不要省略 `machine` 对象。
- `camera`（相机设备信息）：相机型号（`ILCE-7RM3`）、固件版本（`v3.10`）、构建字符串（如 `37113_08.2019110603`）、相机序列号（程序能读取时写入 `serial`，读不到写空字符串）、USB PID（`0336`/`0BFF`）、USB 模式（`msc`/`service`）、当前驱动（`libusb0`/`USBSTOR`/`none`）、是否已连接。即使不是相机操作错误，也尽量带上最近一次已知的相机/固件信息（没有则留空）。
- `app`：运行时信息：应用版本、渠道、是否 frozen、Python 版本、Qt 版本、本次启动运行秒数 `uptime_sec`、`install_id`、`session_id`。
- **电脑 IP**：由服务端接收请求时记录（见 3.3 与第 7 节），不要求客户端探测公网 IP。
- 客户端脱敏（发送前执行；服务端建议再做一层兜底）：
  - `C:\Users\<用户名>\...` → `C:\Users\<USER>\...`；`/home/<用户名>/...` → `/home/<USER>/...`；
  - `%LOCALAPPDATA%`、`%APPDATA%` 保留为环境变量占位；
  - `sharecode=...`、`token=...`、`password=...`、`api_key=...`、`authorization: ...` 等值替换为 `***`；
  - **不采集**：照片/视频、LUT 文件内容、账号密码、Wi‑Fi 密码、电脑硬件序列号、MAC 地址、屏幕截图、键盘输入；相机序列号仅在程序能读取时作为相机设备信息写入 `camera.serial`（见第 7 节隐私说明）。
- 关闭方式：设置页/资源包页提供“出错时自动上传错误日志与设备信息帮助修复（含电脑/相机信息与 IP，不上传照片或 LUT 内容）”复选框（QSettings `errorReportEnabled`，默认 `true`）；关闭后只写本地日志，不生成上传队列。界面与手册必须有上述说明与隐私告知。

### 6.5 发送示例（Python，桌面端会按此实现）

```python
import json, gzip, urllib.request, uuid

def upload_error_report(api_base: str, app_key: str, report: dict) -> None:
    url = api_base.rstrip("/") + "/api/v1/error-reports" if "?" not in api_base else api_base + "/api/v1/error-reports"
    body = json.dumps(report, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    req = urllib.request.Request(url, data=body, method="POST", headers={
        "Content-Type": "application/json; charset=utf-8",
        "X-App-Key": app_key,
        "User-Agent": "A7R3-SD-Installer/0.3.6 (Windows)",
        "Accept": "application/json",
    })
    with urllib.request.urlopen(req, timeout=10) as resp:
        data = json.loads(resp.read().decode("utf-8"))
        if resp.status >= 300 or data.get("ok") is False:
            raise RuntimeError(f"report upload failed: HTTP {resp.status} {data}")
```

> 注意：`api_base` 若带 WorkBuddy 网关查询串（`?...`），直接按字符串拼 `/api/v1/error-reports`，不要用 `urljoin`（会丢掉查询串）。上面示例已区分两种情况。

### 6.6 上报 JSON 示例（来自 v0.3.4 的真实 `/tmp_bt` 故障，已脱敏）

```json
{
  "schema_version": 1,
  "report_id": "3e0f5c9a-7d3b-4c1e-9a2f-1b2c3d4e5f60",
  "created_at": "2026-12-30T00:35:12+08:00",
  "app": {
    "name": "A7R3-SD-Installer",
    "version": "0.3.5",
    "channel": "release",
    "install_id": "a1111111-2222-4333-8444-555555555555",
    "session_id": "b1111111-2222-4333-8444-555555555555",
    "uptime_sec": 42,
    "frozen": true,
    "python": "3.13.12",
    "qt": "6.9.0"
  },
  "machine": {
    "os_name": "Windows 11",
    "os_version": "10.0.22631",
    "os_build": "22631.4460",
    "os_edition": "Professional",
    "architecture": "AMD64",
    "hostname": "DESKTOP-7K2M9Q",
    "manufacturer": "LENOVO",
    "model": "20XW00ABCD",
    "cpu": "Intel(R) Core(TM) i7-1165G7 @ 2.80GHz",
    "cpu_cores": 8,
    "total_ram_mb": 16384,
    "system_drive_free_mb": 123456,
    "screen": "1920x1080 @ 100%",
    "locale": "zh-CN",
    "timezone": "Asia/Shanghai",
    "admin": true
  },
  "camera": {
    "connected": true,
    "model": "ILCE-7RM3",
    "firmware": "v3.10",
    "build": "37113_08.2019110603",
    "serial": "S01-1234567",
    "usb_pid": "0336",
    "usb_mode": "service",
    "driver": "libusb0"
  },
  "error": {
    "kind": "camera_operation_failed",
    "severity": "error",
    "component": "camera_worker",
    "stage": "camera_install_backup_upload",
    "code": "CAMERA_TIMEOUT",
    "type": "TimeoutError",
    "message": "Service terminal command timed out after 60s (cmd=': > /tmp_bt/nf10h')",
    "user_facing_title": "相机操作失败（退出码 1）：相机临时内存不可写（/tmp_bt 未就绪）",
    "traceback": "Traceback (most recent call last):\n  File \"tools\\install_persistent_entry.py\", line 357, in cmd_install\n    nf10_backup.upload_helper(sh, helper.read_bytes())\nTimeoutError: Service terminal command timed out after 60s",
    "fingerprint": "sha256:0f4d5e6a7b8c9d0e1f2a3b4c5d6e7f8091a2b3c4d5e6f708192a3b4c5d6e7f80"
  },
  "context": {
    "view": "camera",
    "action": "persistent_entry.install",
    "memory_plugin_version": "3.4",
    "upstream": { "main_commit": "0586279", "last_checked_at": "2026-12-30T00:34:50+08:00", "last_error": "" },
    "sd": { "target_kind": "removable", "drive": "M:", "filesystem": "exFAT", "capacity_bytes": 64000000000, "free_bytes": 58000000000 }
  },
  "logs": {
    "source": "app.log + worker stderr",
    "truncated": true,
    "line_count": 240,
    "text": "2026-12-30 00:35:09 [INFO] [工作器] 启动相机操作：install\n...\n[*] 步骤 1/4: 完整读回备份 /dev/nflasha10（仅写 /tmp_bt 内存，零闪存写入）...\n...\nash: can't create /tmp_bt/nf10h: Read-only file system\nTimeoutError: Service terminal command timed out after 60s\n"
  }
}
```

> 该示例的 `client_ip` 不会出现在请求体里：服务端收到请求后会额外记录 `server.client_ip`（示例为 `203.0.113.25`）并在后台展示。

---

## 7. 隐私与安全要求

1. **上传端**：`X-App-Key` 是公开客户端凭证，不能当作管理员密码。服务端必须限制 body 大小（512 KiB）、字符串长度、字段类型、速率，拒绝非法 schema；不要执行、反序列化危险对象或访问日志里出现的 URL。
2. **管理端**：所有 `/api/v1/admin/*`（除登录）都要认证；管理员密码只存哈希；登录限流；Cookie 加 `HttpOnly; Secure; SameSite=Lax`；跨域请求要校验 Origin/CSRF token。
3. **内容安全**：后台把 `message`、`traceback`、`logs.text` 当纯文本渲染，不能 `v-html`/`innerHTML` 直接插入 HTML；下载文件名只用 `report_id`。日志里可能有尖括号/链接，禁用自动链接或仅允许安全白名单。
4. **HTTPS**：仅允许 HTTPS；官网网关的 sharecode 不写入服务端日志明文（URL 自带 sharecode 时，访问日志需脱敏或关闭 query 日志）。
5. **数据采集范围（明确告知）**：错误信息与日志、应用/运行时版本；Windows 名称/版本/构建号/版本类型/架构、计算机名、电脑厂商/型号、CPU/核心数、内存总量、系统盘剩余空间、屏幕分辨率/缩放、语言/时区、是否管理员；相机型号/固件/build/相机序列号（能读取时）/USB PID/USB 模式/驱动/是否连接；SD 卡目标类型/盘符/文件系统/容量/剩余空间与资源版本；客户端 IP（服务端接收请求时记录，**明文入库并在管理后台显示**，同时保存加盐哈希）。**不采集**：照片/视频、LUT 文件内容、账号密码、token/sharecode、Wi‑Fi 密码、电脑硬件序列号、MAC 地址、屏幕截图、键盘输入、摄像头/麦克风。
6. **用户告知与关闭**：桌面端设置/手册必须明确说明上面收集的项目（尤其是 **IP、计算机名、电脑型号、相机序列号**）；提供“出错时自动上传错误日志与设备信息帮助修复”开关（QSettings `errorReportEnabled`，默认开启）；关闭后只写本地日志、不上传。官网可放“错误上报说明”（收集字段、用途、保留期、联系方式）。
7. **后台展示与访问**：`client_ip`、主机名、相机序列号等只允许管理员查看；不要通过公开 API 返回；建议记录管理员登录与删除操作日志（可选）。默认保留 90 天，支持管理员删除单条。
8. **不要**在错误日志里记录 `INGEST_KEY`、管理员 token、`X-App-Key` 以外的密钥。服务端错误响应也不要回显完整请求体。

---

## 8. 验收测试用例（WorkBuddy 实现完成后逐项对）

先准备 `sample_report.json`（可直接用 2.1 或 6.6 的 JSON），把 `{api_base}`、`<INGEST_KEY>` 换成实际值：

```bash
# 1) 正常上传：期望 201，ok=true，deduplicated=false
curl -i -X POST "{api_base}/api/v1/error-reports" ^
  -H "Content-Type: application/json" ^
  -H "X-App-Key: <INGEST_KEY>" ^
  --data-binary @sample_report.json

# 2) 同一 report_id 再传一次：期望 200，deduplicated=true，后台不新增记录
curl -i -X POST "{api_base}/api/v1/error-reports" ^
  -H "Content-Type: application/json" -H "X-App-Key: <INGEST_KEY>" ^
  --data-binary @sample_report.json

# 3) 缺少 X-App-Key：期望 401 invalid_app_key
curl -i -X POST "{api_base}/api/v1/error-reports" -H "Content-Type: application/json" --data-binary @sample_report.json

# 4) 登录后台（换成测试管理员账号）：期望 200 + token
curl -i -X POST "{api_base}/api/v1/admin/login" -H "Content-Type: application/json" ^
  -d "{\"email\":\"<admin>\",\"password\":\"<password>\"}"

# 5) 列表未带 token：期望 401；带 token 可以筛选分页
curl -i "{api_base}/api/v1/admin/error-reports?status=new&page=1&page_size=50"
curl -i -H "Authorization: Bearer <token>" "{api_base}/api/v1/admin/error-reports?status=new&page=1&page_size=50"

# 6) 详情 / 更新状态 / 删除
curl -i -H "Authorization: Bearer <token>" "{api_base}/api/v1/admin/error-reports/<report_id>"
curl -i -X PATCH "{api_base}/api/v1/admin/error-reports/<report_id>" -H "Authorization: Bearer <token>" -H "Content-Type: application/json" -d "{\"status\":\"triaged\",\"admin_note\":\"testing\"}"
```

> 若 `api_base` 带 `&`，在命令行中务必整体加引号。

功能验收清单：

- [ ] 上传成功（201），后台列表出现记录，详情能看到完整 message、traceback、logs、context、app.version、fingerprint、machine（Windows 版本/电脑设备）、camera（型号/固件/设备信息）与 client_ip（服务端记录的 IP）。
- [ ] 详情与列表能看到 `server.client_ip`（真实访问 IP，而不是客户端自报值）、`machine`（Windows 名称/版本/构建/架构/主机名/电脑型号/CPU/内存/管理员）、`camera`（型号/固件/build/序列号/USB PID/驱动）与指纹；用外网/代理两种方式测试 IP 取值正确（按 3.3 可信代理规则）。
- [ ] 重复 `report_id` 返回 200 + `deduplicated:true`，后台不重复新增（`duplicate_count` 可 +1）。
- [ ] 缺字段 / `schema_version` 非 1 → 400；body > 512 KiB → 413；缺/错 `X-App-Key` → 401。
- [ ] 同 `install_id` 超过 20 条/小时 → 429 + `Retry-After`；服务端重启后数据仍在。
- [ ] 登录成功返回 token；错误密码 401；未认证访问 admin 接口 401；登出后 token 失效。
- [ ] 列表支持 `status`、`app_version`、`kind`、`q`、`from`、`to`、`page`、`page_size` 并按 `received_at` 倒序。
- [ ] PATCH 修改状态/备注生效；`status=resolved` 写入 `resolved_at`；刷新后仍在。
- [ ] 上报内容里的 `<script>alert(1)</script>` 在后台只显示为文本，不执行。
- [ ] 用桌面端同款网关 URL（带 sharecode/x 前缀）实际 `curl` 成功；后台管理页链接可打开并登录。
- [ ] 保留期清理任务（如已实现）不会误删未到期记录。

---

## 9. WorkBuddy 交付时需要回给我们的信息

1. 最终 `api_base`（粘贴完整字符串，含网关 query 时原样给出）以及 `POST {api_base}/api/v1/error-reports` 可用的证明（curl/截图/返回体）。
2. `INGEST_KEY`（`X-App-Key` 的值）。
3. 后台管理页 URL，以及供验收的管理员测试账号（验收后请改密或禁用测试账号）。
4. 管理端认证方式（Bearer token 或同源 Cookie）、列表/详情/PATCH 的最终路径和字段是否与本指导书一致；如有差异请列出。**服务端如何取得真实客户端 IP**（直接 socket 地址，还是网关注入 `X-Forwarded-For` / `X-Real-IP` 的哪个头）必须说明并实测。
5. 数据保留期、限流参数、是否支持统计/删除接口。
6. 给桌面端的一段简短说明：期望请求头、成功状态码、是否需要 gzip（v1 约定不需要）、网关是否有特殊要求。

---

## 10. 附：接口路径速查

| 方法 | 路径 | 认证 | 用途 |
|---|---|---|---|
| POST | `/api/v1/error-reports` | `X-App-Key` | 桌面上报错误日志（自动/排队重试） |
| POST | `/api/v1/admin/login` | 账号密码 | 管理员登录，返回 token/Cookie |
| POST | `/api/v1/admin/logout` | 管理员 | 登出/撤销 token |
| GET | `/api/v1/admin/error-reports` | 管理员 | 列表、筛选、分页 |
| GET | `/api/v1/admin/error-reports/{report_id}` | 管理员 | 单条详情（含完整日志与上下文） |
| PATCH | `/api/v1/admin/error-reports/{report_id}` | 管理员 | 更新 `status` / `admin_note` |
| DELETE | `/api/v1/admin/error-reports/{report_id}` | 管理员 | 删除单条（推荐/可选） |
| GET | `/api/v1/admin/error-reports/stats` | 管理员 | 统计（可选） |

**管理页面最小功能**：登录 → 错误列表（时间、版本、kind/component、类型、消息摘要、IP、Windows 版本、相机型号/固件、状态、指纹/重复数）→ 筛选与分页 → 详情（message/traceback/logs/context 纯文本展示、复制/下载日志，以及完整的电脑设备信息、相机信息与 IP）→ 状态与备注 → 保存。建议在首页加“近 7 天上报数 / 待处理数 / 按版本分布”，方便快速发现新版本引入的问题。
