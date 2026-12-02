# docs/storage.md — 统一存储层机制

> 配套 `AGENTS.md`「存储」分文档。本文只讲**机制**：统一存储门面、NVS 与 littlefs 两条后端、挂载约定、分区表与依赖。业务如何使用存储（写什么 key、存什么文件）不在此范围。

## 1. 统一存储门面（REQ-38）

`components/framework/storage/` 提供统一存储门面 `framework::storage::Storage`：

- **`Storage::Init()` 幂等**：初始化 NVS 与 littlefs 两个后端，可安全多次进入；失败仅降级（挂载失败不阻断启动），打印 `[framework] storage init degraded: ...`。
- 应用组件后续直接取用，无需各自初始化存储：
  - `Storage::nvs()`：NVS 后端（KV 整值）。
  - `Storage::file()`：littlefs 文件后端（真实文件读写）。

由 `framework::App::Init()` 在装配第 0 步统一调用 `Storage::Init()`（在任何板级/应用组件取用存储之前）。

## 2. 两条后端

| 后端 | 用途 | 挂载 / 访问 |
| --- | --- | --- |
| NVS（`storage/nvs/`） | KV 整值（如设备开通凭据、绑定标记） | `nvs_flash` 分区（`nvs`），经 `Storage::nvs()` |
| littlefs（`storage/littlefs/`） | 真实文件（资产、配置、日志等） | 挂 `/storage`，经 `Storage::file()` |

- littlefs 依赖 `joltwallet/littlefs`（`^1.22.3`，与 `xiaozhi-esp32-embedded` 同款；`espressif/esp_littlefs` 已从 registry 下线，用此同源替代）。组件依赖见 `components/framework/idf_component.yml`。
- 头文件：`storage/include`、`storage/nvs/include`、`storage/littlefs/include`，经 `framework` 的 `INCLUDE_DIRS` 暴露。

## 3. 分区表约定

各 board 的 `partitions.csv`（工程根不再保留，避免跨板误用）在默认 `single_app` 布局基础上追加 littlefs 数据分区：

```csv
nvs,      data, nvs,     0x9000,   0x6000,
phy_init, data, phy,     0xf000,   0x1000,
factory,  app,  factory, 0x10000,  0x100000,
storage,  data, littlefs, ,        0x100000,
```

- `storage` 子类型为 `littlefs`，由 `framework::storage::Storage::Init()` 挂载于 `/storage`。
- 每板 `sdkconfig.defaults` 设 `CONFIG_PARTITION_TABLE_CUSTOM=y` 并指向本板 `partitions.csv`（如 `components/board_qemu/partitions.csv`）。

## 4. 依赖声明

框架组件 `REQUIRES nvs_flash littlefs`（存储为框架接口依赖，随框架传递给依赖方板级/应用组件）。`littlefs` 组件名即 `joltwallet/littlefs` 的 REQUIRES 名（非 `esp_littlefs`）。

## 5. 使用约定

- **不要手改生成物 / 第三方组件**：`nvs_flash` / `littlefs` 由 IDF 与 Component Manager 提供，改动应在 `components/` 内以本地包装方式实现。
- **先 Init 后取用**：任何组件在 `framework::App::Init()` 完成（`Storage::Init()` 后）的运行时取用 `Storage::nvs()` / `Storage::file()`；不要在全局构造期提前访问。
- **降级容忍**：`Storage::Init()` 失败不阻断启动，但后续存储读写可能失败，业务侧应处理 `Storage` 返回错误。
