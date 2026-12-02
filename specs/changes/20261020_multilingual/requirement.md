# 多语言（界面文字 + 提示音）需求台账（合并总工单 20261020_multilingual）

> 本工单聚合 multilingual 组件（`specs/specs/multilingual/`）2026-09-19 需求定调轮 + 2026-10-20 迁移对齐轮，按时间顺序分节保留原文（照搬旧 `specs/multilingual/` 四文件的需求/验收/设计原文，不丢失追溯）；完成报告见 `20261020_multilingual_report.md`。组件现状（需求清单 F-n/AC/设计/任务）以 `specs/specs/multilingual/` 为准。
>
> 迁移说明（2026-10-20）：本台账由旧四文件结构（`specs/multilingual/requirements.md`/`spec.md`/`design.md`/`tasks.md`）迁入时建立。REQ-x 编号为**映射溯源键**（组件 spec.md 保留 REQ→F 映射表）；各节「组件现状入口」指向迁移后的 F-n 归属。**本组件从未进入实现轮**（旧 `.loop-state.json` `rounds: []`），故无实现验收轮可留档，仅有需求定调与迁移对齐两节。

## 20260919_multilingual 多语言机制初版（REQ-1~10，规格已定稿 · 未实现）

- 需求 ID：`20260919_multilingual`
- 创建时间：2026-09-19
- 状态：draft（**规格已定调，实现从未落地**——20261020_multilingual 迁移逐条核实，见组件 checklist DEC-2）
- 涉及子工程：xiaozhi-esp32-embedded2（跨组件依赖 OTA 语言下发 / asset-build 资源打包 / clock-theme·font-render 显示消费）
- 组件现状入口：`specs/specs/multilingual/spec/spec.md`（F-1~F-6，均标未落地）、`plan/embedded2-api.md`（目标接口 + 偏差⑤）

#### 背景 / 目标（原文留档）

重构工程 `xiaozhi-esp32-embedded2` 当前**没有任何本地化能力**：界面文字（如 `Booting...` / `hello world`）硬编码为英文，提示音（若有）也无语言概念；服务端下发的语言设置无处落地，选板 / 构建期也没有语言选项。

本需求聚焦「**界面文字 + 提示音**」这一最贴近用户感知的多语言能力（**语音对话语种 / ASR·TTS·LLM 语言**不在本需求范围，留待后续 spec）。目标是在 embedded2 上建立一套**运行时、服务端驱动**的多语言机制：语言选择由服务端经 OTA 接口（云端配置）下发，设备写入 NVS，启动再从 NVS 读取——**不做编译期 Kconfig 语言选项**；只支持 `zh-CN` / `en-US`；本地化资源（UI 文案 `language.json`、提示音 `*.ogg`）默认随固件打包、经 littlefs 统一接口读取；显示与音频经本地化加载器取资源，替换现有硬编码文案、在合适时机播放本地化提示音。

#### 范围（原文留档）

- 在范围内：语言设置经 OTA 获取 → 写 NVS（`language`）→ 启动读取并据以初始化加载器；仅 `zh-CN`/`en-US`，OTA 下发其它取值须被拒绝（保持当前值）；UI 文案 `locales/<lang>/language.json` 与提示音 `locales/<lang>/<name>.ogg` 随固件打包、经 littlefs 提供可选覆盖层（`Storage::file()` 优先读取）；统一本地化加载器（`GetString(key,default)` / `GetPrompt(name,&data,&size)`，不引入 JSON 运行时库）；现有硬编码显示文案改经加载器取本地化文本；合适时机（启动完成/进入运行态）经 `Codec` 播放本地化提示音（`boot`）；资源缺失不崩溃、回退 `en-US` → `default` / 静默跳过。
- 不在范围内（非目标）：语音对话语种（ASR/TTS/LLM 系统提示词语言）、服务端按语言选音色与提示词；编译期 Kconfig 语言选项；多于两种语言；资源经 OTA 下发/热更新语言包（本轮 OTA 仅下发「选哪种语言」）；配网等其它 spec 内的显示文案迁移（本需求只改 `application.cc` 既有硬编码）。

#### 原始需求（原文留档）

- **REQ-1（语言设置来自 OTA 接口并持久化 NVS）**：系统须在网络就绪后经 OTA 接口从响应中解析语言设置（限定 `zh-CN`/`en-US`），写入 NVS（`language` 键）持久化；未携带或非法时保持既有 NVS 值不变（不写、不崩）。
- **REQ-2（启动时从 NVS 读取语言）**：系统须在启动早期（早于任何界面文字绘制）从 NVS 读取 `language`；为空或非法时回退默认语言（默认 `zh-CN`，常量可调），并据该语言初始化本地化加载器。
- **REQ-3（仅支持两种语言 zh-CN / en-US）**：本地化资源与解析逻辑仅覆盖两种语言；OTA 下发其它取值须被拒绝（保持当前值），加载器不加载未定义语言。
- **REQ-4（UI 文案资源内嵌默认 + littlefs 覆盖层）**：UI 文案以 `locales/<lang>/language.json`（含 `strings` 键表，键名稳定如 `BOOTING`/`HELLO`）默认随固件内嵌，并支持 littlefs 覆盖层（经 `Storage::file()` 优先读取）；中/英各一份完整键表。
- **REQ-5（提示音资源内嵌默认 + littlefs 覆盖层）**：提示音以 `locales/<lang>/<name>.ogg`（文件名即提示音名，如 `boot.ogg`）默认随固件内嵌，并支持 littlefs 覆盖层；中/英各一组基础提示音（至少 `boot`）。
- **REQ-6（统一加载器，二级查找对调用方透明）**：统一本地化加载器屏蔽资源来源——`GetString(key,default)` 取文案、`GetPrompt(name,&data,&size)` 取提示音二进制；按「assets 覆盖 → 内嵌默认 → en-US 内嵌」二级查找；落应用层、不引入 JSON 运行时库。
- **REQ-7（界面文字本地化）**：显示须经加载器取文案替换硬编码（`Booting...`/`hello world`）；选定语言下呈现对应文本，未覆盖键回退 `default` 字面量。
- **REQ-8（提示音播放）**：合适时机（启动完成/进入运行态）经 `Codec` 播放本地化提示音（`boot`）；加载器返回的二进制须送达 `Codec` 播放接口；选定语言下播对应语言。
- **REQ-9（回退与健壮性）**：资源缺失须不崩溃、回退 `en-US`（字符串缺键再回退 `default`、提示音缺失返 `false` 由调用方静默跳过）；文件经 `Storage::file()` 访问前须 `Exists` 判断。
- **REQ-10（分层与依赖方向）**：加载器落 `main/`（应用层），由 `App::CreateContext()` 早期初始化；框架与板级不得依赖主工程头、不得引入 JSON 运行时库；依赖方向 `main → board_<x> → framework` 不变；提示音播放只经 `Codec` 设备接口，`Codec` 须新增播放能力（默认空实现）。

#### 追加轮 changelog（原文留档）

- 2026-09-19：初版。基于用户纠偏——语言为**运行时服务端驱动**（OTA→NVS→启动读取），仅 `zh-CN`/`en-US`；资源走 littlefs 统一接口（`Storage::file()`），不硬编码挂载点、不引 JSON 库；界面文字 + 提示音首批落地。早期探索曾误判为「编译期 Kconfig 选语言 + 内嵌资源」，已更正（design 偏差第 0 条）。
- 2026-09-19（design 偏差第 1 条）：资源模型由「只放 /assets 分区」改为「内嵌默认 + assets 覆盖」两全模型（标准固件 OTA 仅刷 app 分区不动数据分区，仅放分区会「固件变资源不同步」）。（此「内嵌默认 EMBED_FILES」口径后于 20261020_multilingual 迁移轮按现 asset-build 统一 littlefs 管线再修正，见下节漂移。）

## 20261020_multilingual 结构迁移 + 实现对齐（本工单建立轮）

- 需求 ID：`20261020_multilingual`
- 创建时间：2026-10-20
- 状态：done（迁移轮本身；组件整体 status=draft，REQ/AC 全未落地）
- 涉及子工程：specs（规格资产），不动固件代码
- 组件现状入口：全组件

#### 原始需求（用户指令原文）

「把旧四文件规格 `specs/multilingual/` 迁成 2026-10-19 新规范的聚合根五件套 `specs/specs/multilingual/`，并新建需求台账 `specs/changes/20261020_multilingual/`。范围=迁移+重新对齐实现：逐条对照当前代码修正漂移；已落地未承载的向后补录；写了未落地的保留如实标注。」硬约束：只新建上述两棵路径；严禁编辑共享索引、严禁编辑/删除/移动旧目录或其它组件目录、严禁触碰批次进行中组件；严禁执行构建/测试（验证仅 grep/read）。

#### 业务影响面

- 规格资产重切：四文件 → 聚合根五件套 + 本台账；REQ-1~10 按能力域重切为 F-1~F-6；**AC-1~10 原号全保留**、逐条标未落地 + 追加注记「20261020_multilingual 迁移对齐补录」；TP-1~3 原号保留 + 新增 TP-4~9 补齐 AC 全覆盖。
- 对齐修正（口径变更点）：① **全量未落地如实保留 draft**——逐条 grep/find 证实 REQ-1~10 / AC-1~10 无落地（无 locale 模块/无资源/OTA 不含 language/NVS 无 language 键/Codec 无 PlaySound/`"Booting..."` 硬编码）；② 资源打包模型漂移修正（`EMBED_FILES` 双源 → 单一 littlefs 随固件打包，对齐 asset-build 现管线，checklist DEC-1）；③ OTA 落点路径 `main/services/` → `main/ota/`；④ `"hello world"` 硬编码判据据实去除（现码不存在）；⑤ 语言经 OTA 下发判定为**双端未落地**，新增 `xiaozhi-esp32-server-api.md` 目标契约并交叉引用 `specs/specs/ota/`（AC-16 仅登记 `no_voice_time`）。
- 向后补录：**0 条**——本组件无「已落码未在册」的多语言能力；仅可复用底座在位（`Storage::file()/nvs()`、littlefs `/assets`、`App::CreateContext()`、`CodecDevice`/`GetCodec()`），记于 plan 依赖现状、不占 F/AC。
- 收口边界（与样板 ota 不同，按本任务硬约束）：**未**编辑 `specs.md`/`changes.md`/`README.md` 索引、**未**移除旧 `specs/multilingual/`、**未**触碰 `framework|wifi-provisioning|wake|qemu|db-schema|board-moe|font-render|asset-build|board-waveshare-amoled-175c|log-timestamp|voiceprint` 等批次进行中/已迁目录。

#### U-x 假设（迁移时点核实依据，均只读 grep/find/git log）

- U-1：以现 embedded2 代码为行为事实源——`main/ota/ota_service.cc` 的 `ParseOtaResponse` 不含 `language`；`main/application.cc:57 CreateContext(){return &ctx_;}` 无语言读取、`:166` 硬编码 `"Booting..."`；`components/framework/device/codec.h` 无 `PlaySound`；全仓无 `language.json`/`.ogg`/`locale` 模块。
- U-2：旧 `specs/multilingual/.loop-state.json` `rounds: []` / `current_step: tasks` / `status: draft`；`git log --all -- specs/multilingual` 与全仓多语言相关 commit 均无——证实从未进入实现轮。
- U-3：现资产打包管线为 `main/assets/*` → littlefs `/assets`（`main/assets/README.md`），`EMBED_FILES` 仅用于会被 `#include` 的编译期头文件——构成对旧 design 资源模型的漂移依据。
- U-4：服务端 OTA 响应现不含 `language`（仓内 `language` 命中仅 TTS 模型数据/`config.yaml`）——语言下发整链未落地的判定依据；ota 组件 AC-16 仅 `no_voice_time`。

#### 完成报告

见同目录 `20261020_multilingual_report.md`。

## 验收标准原文留档（AC-1~10，旧 `spec.md` 逐条原文）

> 现状判据（按新目录路径与对齐口径）见 `specs/specs/multilingual/plan/quickstart.md`；本节保留旧文原始命令/判据作追溯。旧文中 `main/services/ota_service.cc` 为历史路径（现 `main/ota/ota_service.cc`）。**以下 AC 全部未落地。**

- **AC-1（REQ-1）**：`main/services/ota_service.cc`（现 `main/ota/`）`ParseOtaResponse` 扩展解析顶层 `language`（`FindTopLevelString` 辅助，不引 JSON 库），仅 `zh-CN`/`en-US` 合法；合法时经 `Storage::nvs().SetStr("language", lang)` 写入。验证：TP-1 结构断言 + TP-2 构建。
- **AC-2（REQ-2）**：`App::CreateContext()` 内经 `Storage::nvs().GetStr("language",...)` 读取，空/非法取 `kDefaultLanguage("zh-CN")`，调 `locale::Locale::Init(lang)`。验证：TP-1 + TP-2 + TP-3（空 NVS→默认 zh-CN）。
- **AC-3（REQ-3）**：白名单 `{"zh-CN","en-US"}` 常量存在，OTA 写入与 NVS 读取均校验，集合外拒绝。验证：TP-1 + TP-3（下发非法值→NVS 不变）。
- **AC-4（REQ-4）**：`main/locale/resources/zh-CN/language.json` 与 `en-US/language.json` 键表含 `BOOTING`/`HELLO` 等且双语正确；`Locale::Init` 二级加载（先 assets 覆盖、回退内嵌默认），轻量解析入 `std::map`（无 JSON 库）。验证：TP-1 + TP-2。
- **AC-5（REQ-5）**：`main/locale/resources/<lang>/boot.ogg` 各一份；`Locale::Init` 构建提示音名→来源索引。验证：TP-1 + TP-2。
- **AC-6（REQ-6）**：`locale.{h,cc}` + `embedded_resource.{h,cc}` 齐备 `Init`/`GetString`/`GetPrompt`/`EmbeddedResource::Get`；语义正确、不引 JSON 库。验证：TP-1 + TP-2。
- **AC-7（REQ-7）**：`OnBoardReady()` 与运行态渲染改 `locale::GetString("BOOTING","Booting...")`/`("HELLO","hello world")`；源码不含裸字面量。验证：TP-1 + TP-3。（迁移注：`"hello world"` 现码不存在，判据收敛为仅 `"Booting..."`。）
- **AC-8（REQ-8/REQ-10）**：`CodecDevice` 新增 `virtual void PlaySound(const uint8_t* data, size_t len)` 默认空实现；合适时机经 `GetBoard()->GetCodec()->PlaySound(...GetPrompt("boot")...)`，返 false 静默跳过。验证：TP-1 + TP-3。
- **AC-9（REQ-9）**：资源缺失不崩溃、按回退次序降级；所有 `Open`/`Exists` 前判存在。验证：TP-1 + TP-3。
- **AC-10（REQ-10）**：加载器落 `main/locale/`，`main/CMakeLists.txt` 登记 `SRCS`+`INCLUDE_DIRS`+`EMBED_FILES`；框架不引主工程头（扫描空）；无 JSON 库（扫描空）。验证：TP-1 + TP-2。（迁移注：资源登记由 `EMBED_FILES` 漂移修正为 littlefs 资产打包，见 checklist DEC-1。）
