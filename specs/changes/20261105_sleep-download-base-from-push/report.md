# SPEC 完成报告：20261105_sleep-download-base-from-push

> 关联需求：`specs/changes/20261105_sleep-download-base-from-push/requirement.md`
> 关联组件：sleep（embedded2 / server / mobile 同归本 spec 管辖）

## AC 覆盖表（本轮实际落点 → 验证手段）

| AC | 本轮落点 | 验证手段与结果 |
| --- | --- | --- |
| F-1 AC-9（主题包动态发现） | 枚举来源 = 下发 `list_url` + 推送 + 已下载；下载地址一律下发直链权威 | host 单测 + server pytest（待 ③ 实现后回填） |
| F-1 AC-11（离线兜底） | 无下发直链 / 清单不可达 → 纯时钟兜底、零 GET、不回落 OTA | host 单测（待 ③ 实现后回填） |
| F-5 AC-1（`self.sleep.start` 受理） | `url` 必填与应答不变；新增可选 `theme_pack_url`/`list_url`；`theme_pack_url` 缺省不阻断进入 | host 单测（待 ③ 实现后回填） |
| F-5 AC-2（场景标识推导） | 仍从 `url` 推导；顺带修 `SceneIdFromManifestUrl` 空串拒绝分支 | host 单测（待 ③ 实现后回填） |
| F-5 AC-13（推送热更新） | 推送完整直链权威，设备零拼装 | server pytest + 设备侧契约对拍（条件项） |

## 文档回流清单（本轮已完成）

- `specs/specs/sleep/specify/spec.md`：F-5 输入 / 口径 / AC-1、F-1 不变量 / 变更记录、工程约束范围、P-1 主流程、subprojects 加 mobile；status / updated 更新。
- `specs/specs/sleep/specify/design.md`：变更日志新增 2026-11-05 轮。
- `specs/specs/sleep/specify/xiaozhi-esp32-embedded2-api.md`：§1.4（新增可选字段）、§1.14（下载形态去 OTA 基址）、§1.19（地址权威顺序去 OTA 回落）。
- `specs/specs/sleep/specify/xiaozhi-esp32-server-api.md`：§1.4（纠正设备端 OTA 基址描述 + 新增 self.sleep.start 随调下发说明）。
- `specs/specs/sleep/specify/data-model.md`：§5.0 下载地址权威顺序去 OTA 拼装。
- `specs/specs/sleep/specify/integration-test.md`：IP-10 链路与断言①⑦。
- `specs/specs/sleep/specify/quickstart.md`：§4.5 补注下载地址权威。
- `specs/specs/sleep/specify/checklists.md`：新增 20261105 闭环 CHK/DEC。
- `specs/specs/sleep/tasks/tasks.md`：新增 20261105 节（T1~T5，三端）。

## 待办（③ 实现 + ④ 验证）

- embedded2：T1 移除编译期基址与拼装；T2 `self.sleep.start` 受理改下发直链；顺带修 `SceneIdFromManifestUrl`。
- server：T3 `sleep_handler` 随调下发 `theme_pack_url`/`list_url`。
- 测试：T4 host 单测缺陷驱动补测（下发直链优先 / 无直链纯时钟兜底零 GET）+ 改既有 OTA 基址断言；T5 server pytest 补下发字段断言。
- 回退方式：单需求一组改动，回滚本轮提交即恢复 OTA 固定基址口径；新字段全为可选、无持久化副作用。
