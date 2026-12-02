# data-model.md — multilingual 公共·数据模型

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./data-model.md` 平移；历史看 git。）

> 本组件**无数据库表**（无服务端持久化结构，语言经 OTA 下发为运行事实、设备侧仅落 NVS）。本文承载：设备侧非易失存储键、UI 文案 `language.json` 字段契约、提示音资源清单与 littlefs 打包布局。**截至 2026-10-20 以下均为目标口径，代码零落地。**

## 1. 非易失存储键（设备侧，语言持久化 · 目标·未落地）

### `language`
- 落点：`framework::storage::Storage::nvs()`（`SetStr`/`GetStr`），键名 `language`（值语义真源在本组件，写入经 OTA 解析触发、读取经启动扩展点触发）· 类型：string · 板级无关

| 项 | 值 |
| --- | --- |
| 取值域 | 仅 `zh-CN` / `en-US`（白名单外不写入） |
| 默认（键缺失/非法时） | `zh-CN`（常量 `kDefaultLanguage`，可调整） |
| 写入方 | OTA 响应解析（F-1/AC-1，**现 OTA 不解析、不写**，`grep language main/` 为空） |
| 读取方 | 应用启动早期 `CreateContext` 扩展点（F-1/AC-2，**现码该扩展点仅返回上下文、不读语言**） |
| 红线 | 缺失/非法保持既有、不写、不崩；不引入编译期 Kconfig 语言选项（语言由服务端驱动） |

**变更记录**
- 20261020_multilingual 迁移登记；据实核查——现 NVS 仅 `wifi` 相关键在用（`provision.cc` 的 ssid/pass），**无 `language` 键读写**，本表为目标态。

## 2. UI 文案 `language.json` 字段契约（随固件打包 · 目标·未落地）

- 形态：单层 `"KEY": "文案"` 键表（可含外层包裹键如 `strings`，加载期轻量扫描注入 `std::map<std::string,std::string>`，**不引 JSON 运行时库**）。
- 布局（littlefs）：`/assets` 挂载根下「语言目录 / `language.json`」，中文与英文各一份完整键表。键名全大写、长期稳定。

| 键 | 中文（zh-CN）示例 | 英文（en-US）示例 | 消费点 |
| --- | --- | --- | --- |
| `BOOTING` | 正在初始化... | Booting... | 应用启动屏（F-4/AC-7，现 `"Booting..."` 硬编码） |
| `HELLO` | 你好 | hello world | 问候位（旧文遗留键；现码已无 `"hello world"` 绘制，键保留供加载器契约） |
| `LISTENING` | 聆听中 | Listening | 会话状态显示（各 spec 迁移，本组件不覆盖显示逻辑） |
| `SPEAKING` | 播报中 | Speaking | 同上 |
| `CONNECTING` | 连接中 | Connecting | 同上 |
| `CONNECTED` | 已连接 | Connected | 同上 |
| `SERVER_NOT_CONNECTED` | 未连接服务端 | Server not connected | 同上 |

- 键缺失回退：`GetString(key, default)` 未命中返调用方传入的 `default` 字面（避免空白）。
- 回退次序：选定语言 → `en-US` → 字面默认（F-3/AC-6/AC-9）。

**变更记录**
- 20261020_multilingual 迁移登记；**现仓库无任何 `language.json`**（`find`/`grep` 均空），本表为目标键表契约。

## 3. 提示音资源清单与打包布局（随固件进 littlefs · 目标·未落地）

### 资源清单

| 提示音名 | 文件（语言目录 / 文件名） | 中文 | 英文 | 触发时机 | 消费点 |
| --- | --- | --- | --- | --- | --- |
| `boot` | `locales/<lang>/boot.ogg` | 需要 | 需要 | 启动完成 / 进入运行态 | `Codec::PlaySound`（F-5/AC-8） |
| （后续可扩）`wake` / `alert` | `locales/<lang>/<name>.ogg` | 预留 | 预留 | — | 非本轮范围 |

- 文件名即提示音名（`boot.ogg` → 名 `boot`）；`GetPrompt(name, &data, &size)` 按「覆盖 → 选定语言 → `en-US` → 失败」取，缓冲加载器持有。

### 打包布局（漂移修正后的目标模型）

- **来源**：资源置于 `main/assets/locales/<lang>/`（littlefs 资产根 `main/assets/` 的子目录），随 `idf.py build` 由 **asset-build** 统一烤进 `assets` 分区镜像（挂载 `/assets`），随 flash/QEMU 启动固化，**不分两步、不运行期填充**。
- **访问**：运行时经 `framework::storage::Storage::file()` **只读**访问，加载器对调用方屏蔽具体挂载点（当前 `/assets`，后续变更不影响调用方）。
- **打包登记**：`main/assets` → littlefs 镜像的构建步骤、分区容量校验、拷贝规则真源在 **asset-build 组件**（`specs/specs/asset-build/`，2026-10-20 已迁入五件套）；本组件只声明「向 `main/assets/locales/` 投放资源、由 asset-build 打包」的消费关系。

**变更记录**
- 20261020_multilingual 迁移登记；**漂移修正**：旧 `design.md` C4/C5/C10 记「`EMBED_FILES` 编译期内嵌进 app 二进制 + `EmbeddedResource::Get` 访问 + `main/locale/resources/<lang>/` 目录 + assets 覆盖层双源二级查找」；现 asset-build 统一 littlefs 管线（`main/assets/*` → `/assets`）取代 `EMBED_FILES` 承载资源（`main/assets/README.md` 明确 `EMBED_FILES` 仅用于会被 `#include` 的编译期头文件），本表改记为**单一 littlefs 来源 + 可选 OTA 覆盖**。落地判据 `find main -iname '*.ogg' / 'language.json'` 现均为空，即未落地。**不选**保留 `EMBED_FILES` 双源——与现资产管线冲突、且会破坏「随固件原子升级」的单一真源。

## 4. 迁移与回滚

- N/A：本组件无数据库结构迁移；`language` 为设备侧 NVS 字符串键、资源为只读 littlefs 资产，改动随固件重编译/重新打包生效，回滚即回退代码、资源目录与 NVS 键。首次落地无历史数据需迁移。
