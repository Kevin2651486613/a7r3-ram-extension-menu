# 在线 LUT 仓库接口（预留 v1）

v0.3.0 的「LUT 工坊」已预埋在线仓库客户端与 UI 入口，但默认不配置任何仓库地址，不影响离线转换。未来上线 LUT 仓库后，只需在应用「LUT 工坊 → 在线 LUT 仓库」填写仓库根地址，或设置环境变量 `A7R3_LUT_REPO_URL`，即可加载。

## 1. 列出 LUT 包

```http
GET {base}/api/v1/lut/packs
```

可选查询参数：`?q=关键词&source=slog3&tag=film&sort=latest&page=1&page_size=24`。客户端 v0.3.1 起会发送这些参数；旧服务器可以只处理 `q` 或全部忽略，客户端仍会在本地做筛选和排序。

响应（JSON）：

```json
{
  "schema": 1,
  "packs": [
    {
      "id": "my-film-pack",
      "name": "My Film Pack",
      "author": "Author",
      "description": "可选说明",
      "version": "1.0.0",
      "format": "zplook",
      "download_url": "/files/my-film-pack.zplook",
      "sha256": "64位小写十六进制 SHA-256",
      "size_bytes": 12345,
      "source": "std",
      "tags": ["film", "warm"],
      "looks_count": 12,
      "updated_at": "2026-12-29T12:00:00+08:00"
    }
  ]
}
```

字段约定：

| 字段 | 必填 | 说明 |
|---|---|---|
| `id` | 是 | 包唯一标识，用于本地文件名（客户端会做安全化处理） |
| `name` | 是 | 展示名称 |
| `format` | 是 | `zplook`（已转换的 A7R3 ZPLOOK01 包）或 `cube`（单个 3D `.cube` 文件） |
| `download_url` | 是 | 绝对 URL 或相对仓库根地址的路径 |
| `sha256` | 是 | 下载文件的 SHA-256；客户端强制校验 |
| `size_bytes` | 是 | 精确字节数；客户端强制校验，最大 64 MB |
| `source` | 否 | `cube` 包的源色彩空间：`std` / `slog2` / `slog3` / `hlg`，默认 `std` |
| `author` / `description` / `version` / `tags` / `category` / `preview_url` / `looks_count` / `download_count` / `updated_at` | 否 | 展示/筛选信息 |

`format = zplook` 时，下载文件必须以 `ZPLOOK01` 开头（8 字节 magic），客户端校验后跳过转换，直接进入一键写入流程。`format = cube` 时，下载文件必须包含 `LUT_3D_SIZE`，客户端将其加入 `.cube` 转换队列。

## 2. 下载包

`download_url` 指向的具体文件（例如 `GET /files/my-film-pack.zplook`）。客户端会：

1. 限制单文件最大 64 MB；
2. 校验字节数 = `size_bytes`；
3. 校验 SHA-256 = `sha256`；
4. `zplook` 检查 `ZPLOOK01` magic，`cube` 检查 `LUT_3D_SIZE`；
5. 写入应用数据目录 `lut_work/repo/`，随后由用户点击「一键开始」才会写 SD 卡。

## 3. 接入方式

- 应用内：`LUT 工坊 → 在线 LUT 仓库` 填写根地址，点击「检查仓库」，选择包后点击「下载并加入队列」。
- 环境变量：`A7R3_LUT_REPO_URL=https://your-domain.example/lut-repo`（应用启动时填入输入框；仍需用户点击检查/下载）。
- 代码位置：`app/core/lut_repo.py`（`LutRepositoryClient.list_packs()` / `download_pack()`）。
- 安全边界：不自动执行远程代码，不自动写卡；所有下载均校验大小、SHA-256 与文件 magic；默认不启用任何在线仓库地址。

## 4. 后续扩展预留

- 仓库根地址可部署为纯静态托管 + 一个静态 `api/v1/lut/packs` JSON 文件（无后端也可）。
- 若未来增加分类/搜索/分页，可在 `packs` 响应中追加字段，客户端会忽略未知字段。
- 不建议返回压缩包/多文件集合；当前 v1 只接受单个 `.zplook` 或单个 `.cube`。若需要打包多个 `.cube`，请先在服务端转换为 ZPLOOK01 后以 `format: "zplook"` 分发。
