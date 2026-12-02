# xiaozhi-esp32-server-api.md — multilingual xiaozhi-esp32-server 接口契约

宪法符合性：沿袭 design.md 门禁结论。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./xiaozhi-esp32-server-api.md` 平移；历史看 git。）

> 本文件只在**涉服务端下发**时补：多语言 REQ-1 的「语言由服务端经 OTA 下发」需要服务端 OTA 响应携带 `language` 字段。**截至 2026-10-20 服务端不下发该字段、设备侧不解析**（见 xiaozhi-esp32-embedded2-api.md §2.2 现码核实），本契约为实现前目标草案。
>
> OTA 端点的整体响应组装契约真源在 **OTA / xiaozhi-service 组件**（已迁 `specs/specs/ota/`，其 `xiaozhi-esp32-server-api.md` 与 `data-model.md` §2 现列字段为 `websocket.url/token`、`close_connection_no_voice_time`/`no_voice_time`、`binding.bound`——**无 `language`**）。本文件只声明 multilingual 对 `language` 字段的消费需求，不重写 OTA 端点整体契约。

## 1. OTA 响应新增字段：`language`（设备侧消费，服务端产生 · 目标）

| 字段路径 | 类型 | 语义 | 缺省/非法处理 | 消费去向（设备侧） |
| --- | --- | --- | --- | --- |
| `language`（顶层，字符串） | string | 设备界面语言标识，仅 `zh-CN` / `en-US` 受支持 | 缺失 / 白名单外 ⇒ 设备**保持既有语言不变**（不写 NVS、不崩） | OTA 解析合法 ⇒ 写设备非易失存储 `language` 键（F-1/AC-1）；启动读取生效（F-1/AC-2） |

- 取值来源：服务端按设备/账号语言设置或默认产生（产生逻辑真源归 OTA / xiaozhi-service 服务端组件，本组件只声明消费）。
- 稳定键名约定：`zh-CN`、`en-US`（大小写敏感，与设备白名单一致）。
- 兼容性：字段缺失时旧/新设备行为均不变（等价于未启用多语言下发），与 `binding.bound`「缺失不动作」同构。

## 2. 落地依赖与归属

- **服务端侧**：在 OTA 响应组装处新增 `language` 字符串字段——属 OTA 服务端子模块改动，须回 OTA / xiaozhi-service 组件对齐轮登记（本组件不重复其端点契约）。
- **设备侧**：`main/ota/ota_service.cc` 的响应解析新增 `language` 取用与白名单校验后 `Storage::nvs().SetStr("language", ...)`——属本组件 F-1/AC-1，落点见 xiaozhi-esp32-embedded2-api.md §2.2。
- **判定**：语言字段是否经 OTA 下发，以现码为准——**当前否**（双端均未落地）。本契约冻结后，两端落地须同步走 OTA 组件与 multilingual 组件的对应 tasks，并保持「缺失保持既有」语义。

## 3. 偏差与对齐记录

- 20261020_multilingual 迁移新建：本文件随「涉服务端下发」条件触发补出。现码核实——`xiaozhi-esp32-server` 无 OTA `language` 下发（仓内 `language` 命中仅为 TTS 多语种模型数据与 `config.yaml`，与 OTA 响应无关）；OTA 设备侧不解析 `language`。故 `language` 下发整链**未落地**，本文件为目标契约。
