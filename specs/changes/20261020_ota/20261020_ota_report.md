# OTA / 云端配置获取完成报告（合并总工单 20261020_ota）

> 本文件聚合 5 个需求/增轮的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/ota/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260918_ota

#### [specify→implement] 2026-09-18 首轮（VERIFY V-OTA-1：AC-1~7 全 PASS）

- **实现**：新增项目级 `main/Kconfig.projbuild` 的 `CONFIG_OTA_URL`（板级无关，所有板共用）；请求版本改取 `esp_app_get_description()->version`，删 `kFirmwareVersion` 占位；删 `kFallbackWebSocketUrl` 兜底与两处回退赋值，`cfg.url` 为空 ⇒ `ESP_LOGW` 告警 + 早退不建连；失败分支（`CreateHttp()`/`Open()`）仅 `ESP_LOGE` 记录不阻断启动；异步触发链路（`kNetworkUp` → 独立任务）保持不变。
- **验证**：默认 QEMU 板 `idf.py build` 退出码 0（`embedded2.bin` 0xe4840，`CreateBoard()` 唯一强符号 @42010b2c）；AC-1~7 结构断言逐条绿（判据原文归档组件 `requirement.md` 末节）。
- **偏差**：① `esp_app_desc.h` 属 `esp_app_format`，追加 `PRIV_REQUIRES`（必要依赖，不改契约）。跨 spec 回写：framework AC-12 口径迁移（允许项目级 `Kconfig.projbuild`，仍禁板级参数）。

## 20260921_ota-gating

#### [specify] 2026-09-21 规格轮（设计 sign-off；实现未随轮落地）

- **规格**：REQ-7~10 门控四则（仅运行态激活 / 进入按网络状态事实补发 / 退出销毁 / 重入重初始化）+ 设计 §8（`armed_` + `Enter`/`Exit` + `kStateEventBase` 订阅方案；退出配网时序前置）。设计张力裁定：选方案 C「切模式关 AP + framework 观测自伤断线后 `ConnectWifi` 自愈 + post-heal `kNetworkUp` 才投 `kProvisionOk`」，拒绝保持 APSTA（残留开放热点）与「标注 self_inflicted 后丢弃」（假 up 更危险）。
- **完成度**：本工单仅闭环了跨组件前置的一半——wifi-provisioning REQ-22（板级 `StopConfigAp` 只切模式、framework `exiting_` 自愈 + 超时兜底）2026-09 落地 [x]；**ota 侧门控与 websocket2 REQ-19 `Stop()` 未实现**。20261020_ota 迁移核实在码零命中，spec 以 F-5「未落地」如实承载（checklist DEC-1），本分节记为规格已定稿、实现转下轮。

## 20260927_ota-retry

#### [implement] 2026-09-27 实现轮（VERIFY：PARTIAL，未收敛）

- **实现**：`OtaTask` 单次请求改重试循环——每轮现取网络接口（`nullptr` ⇒ 停）、每轮清空 cfg、`FetchOtaConfig` 抽出为单次取址单元（`CreateHttp()` 失败同样计一次失败）；退避常量 `kOtaRetryBaseDelayMs=1000`/`kOtaRetryMaxDelayMs=30000` 逐次翻倍封顶，与 WS 重连同口径；失败 `ESP_LOGW` 含尝试次数与下次退避（退避即节流）；`ota_running_` 原子防重入（`ClaimOtaTask` CAS 抢占 / `ReleaseOtaTask` 退出复位，含不建连早退路径）；取得地址后仍走 `ws.Start(net_if, cfg)`，空地址仍早退不加兜底、不投应用事件（用户裁定）。
- **验证**：TP-9 构建 PASS；TP-10 结构断言 PASS（退避常量/循环内 `vTaskDelay`/防重入配对/兜底字面仍空）；AC-14 PASS。**AC-12/13 运行级 BLOCKED**：宿主用户 QEMU 占 5555/5557/8088，AI 侧实例卡 boot 无输出（环境劣化非固件缺陷），转待补跑（tasks V2 / TP-11）。
- **偏差**：③ 范围裁定——门控（REQ-7~10）未落地，本轮不顺带实现，重试停止条件退化为「网络接口不可用」；门控落地后 `Exit()` 置假 `ota_running_` 即在途退出（契约已预留）。

## 20261016_ota-assembly

#### [implement] 2026-10-16 实现轮（VERIFY：AC-15 PASS）

- **实现**：`OtaTask` 交棒点扩展两步——先 `MessageChannel::Instance().Start(make_unique<WebsocketTransport>())`（其内部注册收数回调 + 订阅连接状态），再 `WebSocketService::Start(net_if, cfg)` 触发真实层首连；顺序约束固化（颠倒会丢早期连接事件/首批数据）；不建连分支不创建传输；新增 include 经 `REQUIRES framework` 可达（main→framework 方向合规）。
- **验证**：`idf.py build` 0；AC-15 grep 命中 + 顺序审查 PASS；`main/xiaozhi`、`main/application.cc` 无 `WebsocketTransport`（装配点唯一）。跨 spec 联动：transport AC-11、xiaozhi-service AC-47 同步 PASS。
- **说明**：本轮曾把组件状态置 done——仅指装配轮收敛，不覆盖门控组；20261020_ota 迁移统一校正 implementing。

## 20261020_ota 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS）

- **交付**：旧四文件（`specs/ota/` requirements/spec/design/tasks + `.loop-state.json`）→ 聚合根五件套 `specs/specs/ota/`（spec 六条 F + 基线/约束 + P-1/P-2；unittest TP-1~17；plan 五份：plan.md/data-model.md/embedded2-api.md/quickstart.md/checklist.md；tasks T1~T10 + 未闭环 V1~V4；review 七节归档；`.loop-state.json` 迁移轮）+ 本合并总工单。
- **对齐修正**（代码为事实源）：请求形态 GET→POST+header 契约按现码重写（偏差⑤）；REQ-7~10 未落地核实、F-5 如实标注保留（偏差⑥，DEC-1）；补录 REQ-15/REQ-30 落码能力入 F-6/AC-16/AC-17 + data-model §2 + TP-16/17；`CONFIG_OTA_URL` 默认值现私有部署地址（判据不变）；旧状态文件矛盾统一 implementing。
- **验证**：静态判据按 quickstart §2/§3 复跑全 PASS（AC-1~5/6/7/14/15/16/17/18）；AC-12/13 运行级维持 SKIPPED(env) 不伪装；构建回归随收口执行（tasks T10）；索引同步（specs.md/changes.md/README）与旧目录移除见组件 tasks T10。
- **遗留（转 tasks 未闭环）**：V1 F-5 门控增量（依赖 websocket2 REQ-19）、V2 TP-11 运行补跑、V3 query 残留核对、V4 host 可测性候选。
