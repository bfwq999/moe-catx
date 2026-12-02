# 20261123_bargein-echo-gate 交付证据快照（board-moe · tasks 分节清除前归档 · 2026-11-23）

> 任务 T40 → AC-25 证据（详细表见 `../xiaozhi-service/review/20261123_bargein-echo-gate-delivery.md`）：起播冷却窗 + 单次改写限幅双守卫已落 `moe_codec.cc`（kRefCalStartupCooldownUs=2s / kRefCalRewriteMaxSamples=256，静态断言 grep 命中 :559/:570），相关度门槛与 EMA 系数维持既有取值，校准算法本体零变更；`XIAOZHI_BOARD=moe idf.py -B build_moe build` EXIT=0；真机「单次播报内校准不再连续大幅跳变」归 IT-20 条件项（对端 xiaozhi-service integration-test.md）。commit：26464b74。
