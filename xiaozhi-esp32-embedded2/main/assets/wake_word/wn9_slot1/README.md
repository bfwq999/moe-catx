# /assets/wake_word/wn9_slot1/ —— 唤醒词下载槽 1（双槽翻槽设计）

本目录随出厂 assets 镜像预置（构建期由 `main/assets/` 整体烤进 assets littlefs 分区），
是服务端下发唤醒词模型的**下载槽 1**（与 `../wn9_slot0/` 构成双槽，对齐数字人
`xiaozhi/0|1` 与睡眠 `sleep/0|1` 模式）。`WakeModelUpdate`（`main/ota/wake_model_update.cc`）
把清单内词的模型覆盖下载进**备槽**（活动槽不动，manifest + 逐文件 sha256 校验 + `.part`
原子落盘），完整落盘后按备槽名热装载、成功后降级旧活动槽（删其 `_MODEL_INFO_`）——
esp-sr 模型名 = 目录名，槽名即装载名；槽常量单一真源在
`components/wake_word/include/wake_word/wake_net.h`（`kWakeSlot0Name` / `kWakeSlot1Name`）。

**设计要点（2026-11-22 双槽翻槽）**：
- 活动指针 = 槽内 `_MODEL_INFO_` 是否在位（有效槽 = 完整下载的模型），flash 自描述、
  免 NVS；任意时刻崩溃一致（下载中崩溃 ⇒ 备槽残缺活动槽完好；装载前崩溃 ⇒ 双有效、
  boot 取先者短暂装错词由 OTA 重下发收敛；装载成功后 ⇒ 恰一槽有效）。
- 一致性顺序：先删本槽 `_MODEL_INFO_`（esp-sr 扫描立即跳过）→ 数据文件 → 最后写
  `_MODEL_INFO_`；任一步失败 ⇒ 本槽无效、活动槽未被触碰 ⇒ 回退出厂默认词
  `../wn9l_nihaoxiaozhi_tts3/`（永不覆盖，恒作回退），绝无「新数据 + 旧信息」混搭。
- esp-sr 扫描（`srmodel_sdcard_init`）只认带 `_MODEL_INFO_` 的子目录，纯占位目录安全
  跳过；wakenet create 按 `wn9_<名>` 动态匹配文件名，本 README 与模型文件共存无碍。
