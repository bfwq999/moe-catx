# 20261123_bargein-echo-gate 交付证据快照（tasks 分节清除前归档 · 2026-11-23）

> tasks 分节随交付清除（历史查 git）；本快照保留「任务 → AC → 证据」对账。commit：35e8be81(T57) / 44d6ec75(T58) / 9452b459(T59) / 47fd92d2(T60) / 26464b74(T40+T61) / SPEC 09c6fddd、e4d7a16a。

## xiaozhi-service（T57~T61 · AC-144~149）

| 任务 | AC | 证据 |
| --- | --- | --- |
| T57 host 单测先红 | AC-144/145/146/147 | `test/codec/test_barge_in_abort.cc` 新增四组用例（注释带 AC 号，11 处 AC 标注）；红证据=编译失败（新签名未实现，失败点即新签名） |
| T58 gate 扩五道门 | AC-144~147（gate 层） | `barge_in_gate.h`：ShouldTriggerBargeIn 五参（+in_aec_distrust_window/+afe_feed_overflow_recent）、kAecConvergenceSilenceMs=1500、BargeInBlockedByMicSaturation 单参；host ctest 4/4 passed |
| T59 audio_afe 任务治理 | AC-148 | `afe_audio_engine.{h,cc}`：裸 xTaskCreate→framework::task::Launch（prio 3→4、kInternalFirst、栈 4096 原值平移）、Stop 兜底走 DeleteWithCaps、自删先 UnregisterTask；`grep 'xTaskCreate(' afe_audio_engine.cc` 为空；feed_overflow_count() getter（atomic）；moe 板 build EXIT=0 |
| T60 应用层接线 | AC-144~148（应用侧） | `xiaozhi_app.cc`：playing_ false→true 翻转处清 barge_in_pending_（:2100）+ playback_start_tick_（:2104）；门控调用块五道门接线（:1637 新签名，调用点唯一）+ 饱和守卫单参（:1649）+ AEC 不可信拦截丢弃路径（:1676，日志注明窗内/丢旧） |
| T61 收尾不回归 | AC-149 | run_all_host_tests.sh：25/26 模块绿（clock_pack_roundtrip 失败，master /tmp/clock_master 对照同样失败=既有基线，与本需求无关）；moe 板 build EXIT=0；AC-100~104 口径零变更（gate 既有用例仅签名适配） |

## board-moe（T40 · AC-25）

| 任务 | AC | 证据 |
| --- | --- | --- |
| T40 校准改写收紧 | AC-25 | `moe_codec.cc`：Write 静默→活跃转换记 playback_start_us_（:483）；CalibrateRefDelay 采纳分支守卫①起播冷却窗 2s 只观测不改写（:559，kRefCalStartupCooldownUs）+ 守卫②单次改写限幅 ±256 样本（:570，kRefCalRewriteMaxSamples，钳位日志注明「限幅」）；相关度门槛 kRefCalAcceptCorr 与 EMA 系数维持；moe 板 build EXIT=0；真机三段观测归 IT-20 条件项 |

## 一致性说明

- AC-146 监测窗实现口径微调：任务卡「每批采样差值>0 且距上次采样<1s」实现为「计数最近 1s 内变化过」——语义等价（增长即不可信、稳定即恢复），采样粒度更细（每次门控判定点采样），记入提交说明，不判 gap。
- 实现期发现：T58 新签名使 xiaozhi_app.cc 旧调用点编译失败（拆任务顺序缺陷：签名变更与调用点适配分属 T58/T60）——按同批交付处理，T59 提交说明留痕；规范反思候选见 feedback 登记。
- 零 vp-config、零 DDL、协议零新增帧、服务端/移动端零改动。
