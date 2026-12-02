# 原始需求留档：20261027_pause-release-heavy（离开前台即交还大块资源）

- 需求 ID：`20261027_pause-release-heavy`
- 登记日期：2026-10-27
- 受影响组件：`clock-theme`（主）、`digital-human`（钩子调用方，语义不变、无需改动）
- 受影响子工程：`xiaozhi-esp32-embedded2`
- 需求类型：用户纠正回流（I-4.2）——纠正既有「内存交还」的触发时机

## 1. 原始需求原文

> 为什么要单独一个 `ClockApp::ReleaseHeavyResources()` 这方法呢，不应该在 pause/stop 交还么？

> Pause 也释放

（对话原文摘录，未加工；纠偏针对 `specify/embedded2-api.md` §1.4 把「交还大块内存」独立成方法、只由「内存交还请求」触发的设计。）

## 2. 诉求拆解

1. 交还大块内存（已解码底图 / 动态遮罩与补丁 / 画布）不应只由外部「内存交还请求」触发，而应在**离开前台的生命周期方法**（`Pause` / `Stop`）内一并完成。
2. 由此 `ReleaseHeavyResources()` 不再作为「应用离开前台后还需被外部喊一次才让位」的主要入口；它退为生命周期内部与更新覆盖流程共用的交还动作。

## 3. 元信息

- 触发来源：人工需求评审（对 §1.4 独立方法的质疑）
- 已知代价（人工已知并拍板）：数字人临时接管（3 秒）结束后回到钟表需重新装载容器并解码固定底图，存在一次可感知的重建开销；换来的是「离开前台即不再占用 PSRAM」这一更简单、可预测的内存口径
- 关联既有决策：`digital-human` 组件 `20261025_dh-lazy-load`（内存预算钩子 `Application::ReleaseHeavyResources()` 的引入与 `App::EnterDigitalHuman` 接线）
