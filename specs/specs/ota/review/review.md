# 代码审核与验证留档：ota（按需求 ID 分节）

> **测试追溯指针**：旧 `UT-n`/`TP-n` 为历史编号；现行口径单元测试从 AC 就地派生（测试名带 AC 号），跨单元集成测试设计与旧 TP/UT 映射见 `../specify/integration-test.md`。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论归档于此；组件现状以 `specify/` 为准。命令判据见 `../specify/quickstart.md`。

## 首轮：地址配置化 + 真实版本 + 去兜底（REQ-1~6，2026-09-18）
- **AI 初审**：默认 QEMU 板 `idf.py build` 退出码 0（`embedded2.bin` 0xe4840，`CreateBoard()` 唯一强符号）；AC-1~7 全绿：`CONFIG_OTA_URL` 定义与 sdkconfig 命中、`esp_app_get_description()->version` 在位、`kFallbackWebSocketUrl`/`kFirmwareVersion`/公有云地址字面全仓扫描返回空、空地址分支仅 `ESP_LOGW` 早退。
- **偏差**：① `esp_app_desc.h` 属 `esp_app_format`，追加 `PRIV_REQUIRES`（不改契约）。
- **跨 spec**：framework AC-12 口径迁移（允许项目级 `Kconfig.projbuild`，仍禁板级参数）——即本组件 AC-7 的联动来源。

## 解析换代（2026-09-22）
- **AI 初审**：cJSON 整段解析 + 类型校验落码，`ReadQuoted`/`FindFieldInObject` 已删；解析失败/缺对象/字段非字符串 `ESP_LOGE` 报错留空，落「无地址不建连」分支（杜绝把解析失败伪装成无地址）。AC-3 判据同步改指结构化解析（偏差②）。构建 PASS。

## 生命周期门控设计定稿（REQ-7~10，2026-09-21 规格轮）
- 设计（`armed_` 门控 + 按状态事实补发 + 退出销毁 + 重入重初始化）当时 sign-off，但**实现从未随轮落地**；其跨组件依赖（websocket2 REQ-19 `Stop()`、wifi-provisioning REQ-22 不自伤断网）中仅后者于 2026-09 闭环（framework 侧 `exiting_` 自愈 + 板级只切模式，证据在 wifi-provisioning 组件留档）。

## 退避重试轮（REQ-11~13，2026-09-27）VERIFY **PARTIAL**
- **AI 初审**：构建 PASS；UT-10 结构断言 PASS（退避常量 1000/30000、循环内 `vTaskDelay`、每轮现取接口、`ota_running_` 置/复位配对）；AC-14 PASS。
- **BLOCKED**：AC-12/13 运行级（UT-11）——宿主用户 QEMU 实例占用 5555/5557/8088，AI 侧另起实例卡 boot 无输出（已知宿主环境劣化，与固件无关），未取得重试日志。不判 FAIL、不伪造 PASS。
- **范围裁定（偏差③/DEC 前史）**：本轮不顺带实现门控（依赖未落地），停止条件退化「网络接口不可用」，退出动作置假 `ota_running_` 的契约预留。

## 传输装配轮（REQ-14 / AC-15，2026-10-16）
- **AI 初审**：`idf.py build` 0；`grep -nE "MessageChannel|WebsocketTransport" main/ota/ota_service.cc` 命中且位于 `ws.Start` 之前（顺序约束，先装配后起连）；`main/xiaozhi` 与 `main/application.cc` 无 `WebsocketTransport`（装配点唯一）。跨 spec 联动：transport AC-11、xiaozhi-service AC-47 同步 PASS。
- **结论**：该轮曾把 ota 状态置 done——仅指 REQ-14 装配轮收敛，不覆盖门控组（REQ-7~10）；2026-10-20 迁移时据实校正回 implementing（见下节）。

## 20261020_ota 结构迁移 + 实现对齐（2026-10-20）
- **AI 初审**：
  - 五件套齐套（plan/unittest.md/checklists + plan 五份 + tasks + review + .loop-state.json）；REQ-1~14 全量映射 F-1~F-5 + 基线/约束，AC-1~15 原号零变更，新增 AC-16~18、TP-15~17。
  - 对齐核实（代码为事实源）：请求形态 POST+header 与旧 GET 记载漂移 ⇒ 偏差⑤ 按现码重写契约；`armed_`/`Enter`/`Exit`/`kStateEventBase` 订阅/`Stop` 调用零命中 ⇒ REQ-7~10 未落地，F-5 如实标注（偏差⑥，checklist DEC-1 人工裁定保留需求）；`no_voice_time`/`binding.bound` 解析在码未在册 ⇒ 补录 F-6/AC-16/AC-17；`CONFIG_OTA_URL` 默认值为私有部署地址（AC-1 判据不变）。
  - 旧状态文件矛盾（requirements 头 `done` vs design 头 `implementing` vs 门控未实现）：迁移后统一为 `implementing`，判据口径记 spec 验证状态汇总表。
- **静态复跑**：AC-1~5/6/7/14/15/16/17/18 quickstart §2/§3 判据全 PASS；构建回归随收口执行（tasks T10）。
- **遗留（转 tasks 未闭环节）**：V1 门控增量、V2 UT-11 运行补跑、V3 query 残留核对、V4 可测性候选。
- **人工终审**：待用户复核本迁移（结构变更 + 口径对齐；需求语义除 POST 形态修正外无变更）。


## 20261028_specs-rewrite 迁移快照

> 自 `spec/spec.md`「验证状态汇总」原文照抄迁移（不校真伪）；现行规范下覆盖状态以 changes 报告与测试代码为准。

| 组 | 状态 |
| --- | --- |
| AC-1~5、6、7、15、18（结构/构建/装配断言） | PASS（末次复跑 2026-10-16 装配轮；AC-1 默认值改私有地址后判据不变） |
| AC-14 | PASS（2026-09-27 实现轮） |
| AC-12/13 运行级 | SKIPPED/BLOCKED（宿主 QEMU 端口占用，2026-09-27 记；待空闲环境补跑 TP-11） |
| AC-16/17（配置扩展项） | PASS（静态面，随 xiaozhi-service 2026-09-25/26 轮；运行级条件项随 xiaozhi-service AC-35） |
| AC-8~11（F-5 生命周期门控） | **未落地**（依赖 websocket2 显式停止 + wifi-provisioning 不自伤断网，跨组件改动集） |
