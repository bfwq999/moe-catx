---
feedbackId: FB-20261130-codec-refcount
deviationType: 规范缺口
status: 待挑选
date: 2026-11-30
source: 20261130 真机排查（wake 后上行零帧）
---

# 多方共享底层资源句柄（codec/音频通路）缺引用计数判据

## 期望 vs 实际

- **期望**：多个模块共享同一路底层资源（板级 codec 设备 `in_dev_`/I2S 通路：小智会话采集、板级唤醒检测、音乐态打断监听三方共享）时，任何一方 `Start/Stop` 不得影响他方的资源可用性。
- **实际**：板级 `StartInput/StopInput`（`waveshare_codec.cc`）直通 `esp_codec_dev_open/close`，无引用计数——`esp_codec_dev_open` 二次调用幂等返回（无独立引用），一次 `close` 即清 `input_opened` 并 disable 通路。任何一方关闭即掐断全体：20261130 播放期裸麦检测（AC-172）的 `StopDetection → StopInput` 把会话采集 RX 一并关闭，配合 `32e4e3e7` 引入的会话期 AFE 懒建时序变化，真机表现为 wake 后上行零帧、设备零日志、30s byebye。

## 根因归因

- 板级 codec 生命周期共享属**未约束边界**：`board-moe`/`xiaozhi-service` spec 未约定"共享资源句柄的启停语义"，多个需求（F-18 会话采集、AC-172 播放期裸麦检测、音乐态打断监听）各自直呼 `StartInput/StopInput`，互不知晓。
- `32e4e3e7`（会话空闲释放 AFE + 会话期懒建）在共享无计数的土壤上改变了会话启动时序，触发上述竞态——回退修复①（恢复引擎常驻）作为止血，音乐态内存问题遗留待正确方案。

## 回流落点建议

- **单工程/跨工程判据**：建议在板级工程（`board-moe` 相关 spec 或 embedded2 `AGENTS.md`/`docs/board-dev.md`）沉淀判据——「多方共享的底层资源句柄（codec、I2S、显示通道等）的 open/close 必须经引用计数封装；任何新增共享方接入前必须核对该封装存在，直呼底层 open/close 即规范违反」。若认可为跨子工程公共 MUST，落各工程 `AGENTS.md`「跨工程基线」`CB-n`。
- 附带判据：「采集/输出通路 Read 失败不得静默循环」——`AudioInputTask` 对 `codec_->Read <= 0` 静默 continue 是本次排查耗时过半的直接原因，建议要求 Read 连续失败 N 次须打限频告警。
