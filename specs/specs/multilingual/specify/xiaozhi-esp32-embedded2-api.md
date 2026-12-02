# xiaozhi-esp32-embedded2-api.md — multilingual（xiaozhi-esp32-embedded2）接口契约

宪法符合性：沿袭 design.md 门禁结论。

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./embedded2-api.md` 平移；历史看 git。）

- 契约来源：本文件是 embedded2 侧多语言**目标**接口契约的定义处（其余子工程文档只引用；字段/键口径看 `data-model.md`，服务端下发看 `xiaozhi-esp32-server-api.md`）。
- 落点（目标）：`xiaozhi-esp32-embedded2/main/locale/`（加载器，`namespace locale`）+ `main/ota/ota_service.cc`（语言字段解析与写存储）+ `main/application.cc`（启动读语言 + 屏显取文案 + 播放触发）+ `components/framework/device/codec.h`（`PlaySound` 默认空实现）。
- **落地状态（2026-10-20 逐条核实）：以下全部接口在现码中不存在**——无 `locale` 命名空间/`GetString`/`GetPrompt`/`Init`；`CodecDevice` 无 `PlaySound`；`ota_service.cc` 不解析 `language`；`application.cc` 启动屏硬编码 `"Booting..."`。本文件为**实现前的接口冻结草案**，非现状。

## 1. 加载器对外契约（`namespace locale`）· 目标·未落地

### `locale::Init(const char* lang)` —— 按语言初始化  [覆盖 AC-2, AC-3, AC-6, AC-9]
- 入参：`lang`（`zh-CN` / `en-US`）
- 出参：无
- 失败语义：白名单外取值 → 取默认语言（中文）加载，不崩溃
- 处理逻辑（目标）：校验白名单 → 按「覆盖 → 选定语言 → `en-US`」经统一文件接口加载文案键表入内存表 → 构建「提示音名 → 来源」索引 → 全程文件访问前判存在
- 变更记录：`20261020_multilingual` 迁移登记（现码无此入口）

### `locale::GetString(const char* key, const char* default_text)` —— 取界面文案  [覆盖 AC-6, AC-7, AC-9]
- 入参：`key`（稳定键名）、`default_text`（字面默认）
- 出参：`const char*`（命中返本地化文案，未命中返 `default_text`）
- 失败语义：内存表缺键 → 返 `default_text`（避免空白）
- 处理逻辑（目标）：查 `strings_` 内存表；缓冲加载器持有，调用方只读
- 变更记录：`20261020_multilingual` 迁移登记（现码无此入口；旧 `EmbeddedResource` 相关符号随打包模型漂移去除）

### `locale::GetPrompt(const char* name, const uint8_t** data, size_t* size)` —— 取提示音二进制  [覆盖 AC-5, AC-6, AC-8, AC-9]
- 入参：`name`（提示音名，如 `boot`）；出参：`data` / `size`（命中填充）
- 出参：`bool`（命中 true / 全未命中 false）
- 失败语义：覆盖 → 选定语言 → `en-US` 均无 → 返 `false`，调用方静默跳过
- 处理逻辑（目标）：按回退次序经统一文件接口读取 ogg 二进制，缓冲加载器持有
- 变更记录：`20261020_multilingual` 迁移登记（现码无此入口、无 ogg 资源）

## 2. 语言落地与跨接口流程 · 目标·未落地

### 2.1 启动读语言并初始化（`App::CreateContext()` 扩展点内）  [覆盖 AC-2, AC-3]
```
CreateContext():  // 现码：仅 return &ctx_（framework::App::Init 第①步、Storage::Init 之后、OnBoardReady 之前）
    Storage::nvs().GetStr("language", buf, &len);          // 目标新增
    lang = (空 或 不在白名单{"zh-CN","en-US"}) ? kDefaultLanguage("zh-CN") : buf;  // 目标新增
    locale::Init(lang);                                     // 目标新增
```
- 时序约束：早于任何界面文字绘制（`OnBoardReady`）。
- **现码核实**：`main/application.cc:57 App::CreateContext() { return &ctx_; }`，无 `GetStr("language")`、无 `locale::Init`。

### 2.2 OTA 语言字段解析与写存储  [覆盖 AC-1, AC-3]
- 目标落点：`main/ota/ota_service.cc` 的响应解析（现用 cJSON，见 ota 组件）中新增顶层 `language` 字符串取用；仅值 ∈ 白名单时经 `Storage::nvs().SetStr("language", lang)` 写入；缺失/非法不写、保持既有。
- **现码核实**：`ParseOtaResponse` 仅解析 `websocket.url/token`、`close_connection_no_voice_time`（→ `voice_timeout_ms`）、`binding.bound`（→ `Binding::SetBound`）——**不含 `language`**（`grep language main/` 空）。语言下发依赖服务端先携字段（见 `xiaozhi-esp32-server-api.md`，亦未落地）。
- 跨组件：本解析扩展的**装配落点属 ota 组件**，与 `specs/specs/ota/`（已迁）同源；其 AC-16 仅登记 `no_voice_time` 消费，语言字段为 OTA 侧**新增未落地增量**，须回 OTA 组件对齐轮补 AC。**本组件仅声明消费方**。

### 2.3 屏显取文案（`OnBoardReady()`）  [覆盖 AC-7, AC-9]
- 目标：`display->DrawTextCentered(locale::GetString("BOOTING", "Booting..."), ...)`。
- **现码核实**：`main/application.cc:166 display->DrawTextCentered("Booting...", kInk);`（裸字面量，未落地）。旧文第二处 `"hello world"` 现码不存在，判据收敛为此一处。取到的文案经既有显示通路渲染，字体/钟表契约归 font-render / clock-theme（本组件只声明消费、不重复契约）。

### 2.4 启动完成播放 `boot` 提示音  [覆盖 AC-8, AC-9]
- 目标：合适时机（`kBootComplete` 后 / 进入运行态）经 `GetBoard()->GetCodec()` 取 `CodecDevice`，`const uint8_t* d; size_t n; if (locale::GetPrompt("boot", &d, &n)) codec->PlaySound(d, n);`；取回 `false` 静默跳过。
- **现码核实**：无 `GetPrompt`/`PlaySound`/`boot.ogg`，未落地。

## 3. Codec 播放能力扩展（框架设备接口）· 目标·未落地

### `framework::CodecDevice::PlaySound(const uint8_t* data, size_t len)` —— 默认空实现  [覆盖 AC-8, AC-10]
- 落点：`components/framework/device/codec.h` 的 `CodecDevice` 增虚函数，默认空实现（板级无关、不引主工程头）。
- 板级重载：QEMU 板记日志 + 可选短音；真机板尽力播放 ogg（实现细节后续补强）。
- **现码核实**：`codec.h` 现有 `SetMicMuted`/`SetVolume`/`ApplyVolume`/`StartInput`/`StartOutput`/`Read`/`Write`，**无 `PlaySound`**；`board.h GetCodec()` 返回 `nullptr`（基类默认）。未落地。

## 4. 偏差与对齐记录

- **偏差①（2026-09-19，需求定调）**：早期探索误判「编译期 Kconfig 选语言 + 内嵌资源」；用户纠偏为运行时服务端驱动（OTA→NVS→启动读取），仅 zh-CN/en-US，走 `Storage::file()` 统一接口、不引 JSON 库。设计据此重写 C1~C10。（旧 design 偏差第 0 条）
- **偏差②（2026-09-19，资源放置）**：早先将资源只放 `/assets` 分区，因标准固件 OTA 仅刷 app 分区、不动 littlefs 数据分区，会有「固件变而资源不同步」风险；定调改为「内嵌默认 + assets 覆盖」双源二级查找。（旧 design 偏差第 1 条）
- **偏差③（2026-10-20，迁移对齐 · 打包模型漂移）**：现 asset-build 统一 littlefs 管线（`main/assets/*` → `/assets`，随 build 出镜像、随 flash 固化）已取代 `EMBED_FILES` 承载文案/音频（`main/assets/README.md` 明确 `EMBED_FILES` 只用于会被 `#include` 的编译期头文件）。目标模型由「`EMBED_FILES` 内嵌 + `EmbeddedResource` + assets 覆盖」修正为**单一 littlefs 来源（随固件原子升级）+ 可选 OTA 覆盖**；加载器只认 `Storage::file()`、去 `EmbeddedResource` 符号（见 checklist DEC-1）。此漂移在**落地前**修正，属目标口径调整，不改 REQ/AC 语义。
- **偏差④（2026-10-20，迁移对齐 · OTA 落点路径）**：旧 design/spec 记 `main/services/ota_service.cc`，现 OTA 服务已迁至 `main/ota/ota_service.cc`（ota 组件迁移确认）；历史判据路径据实校正。
- **偏差⑤（2026-10-20，迁移对齐 · 全量未落地）**：逐条 grep 核实 REQ-1~10 / AC-1~10 **全部无落地**（无 locale 模块、无资源、OTA 不含 language、NVS 无 language 键、Codec 无 PlaySound、`"Booting..."` 硬编码、`"hello world"` 已不存在）。旧 `.loop-state.json` `rounds: []` / `current_step: tasks` / `status: draft`、无 git 实现 commit 佐证。本组件状态保留 **draft**，全部 F/AC 正文为**目标设计口径**、如实标注未落地，未压缩伪装、未删除。
- **对齐核实（依赖底座在位）**：`Storage::file()`/`nvs()`（`SetStr`/`GetStr`）、`Storage::Init()`（挂载 `/assets`）、`App::CreateContext()`（`Init` 第①步、`Storage::Init` 后）、`CodecDevice`/`GetCodec()`、`DisplayDevice::DrawTextCentered`——这些**复用底座已在位**，但非多语言能力本身，不构成 F/AC 向后补录。
