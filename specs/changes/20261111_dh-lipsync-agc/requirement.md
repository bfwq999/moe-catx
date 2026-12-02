# 20261111_dh-lipsync-agc · 下行口型自适应能量归一化（跨响度一致口型）

## 需求元信息

- **需求 ID**：20261111_dh-lipsync-agc
- **提出时间**：2026-11-11
- **提出人**：用户（ray）
- **类型**：缺陷根因修复 + 行为升级（既有 F-6 口型驱动的能量预处理口径变更：绝对区间映射 → 自适应归一化相对映射）
- **影响的聚合根**：`digital-human`（设备侧 embedded2 单组件：MouthDriver 能量预处理 + 主题资源 theme.json `voice` 区间；服务端 / 移动端 / 打包工具零影响）
- **需求分支**：`xiaozhi-esp32-dh-lipsync-agc`（git worktree：`/home/leiyf/esp/xiaozhi-esp32-dh-lipsync-agc`）
- **执行口径**：2026-11-11 用户裁定「全按推荐进入实现阶段」——CHK-1 与 DEC-1~5 全按推荐采纳（范围收紧、归一化落 MouthDriver 层、慢速峰值跟踪、voice 区间固定 [0,1] 弃用 bands、延迟线保持 60ms、测试口径 host 单测 + QEMU IT-16）。确认区分节已回写删除，契约冻结，进 ③ IMPLEMENT 连续自主执行段。

## 原始需求（对话原文摘录）

> 嘴型不跟声音同步，只是偶尔开口

### 根因取证（2026-11-11）

- `voice` 行为（audio 型）采用固定绝对区间 `[rms_min,rms_max]=[0.04,0.5]` 连续映射开合度；真实下行 TTS 解码后 RMS 普遍落在 0.02~0.15，处于区间极低端，`open=(rms-0.04)/(0.5-0.04)` 长期≈0（`MouthShape`≈0~1，几乎闭嘴），仅偶发峰值推高 → 表现「偶尔开口」。
- 绝对电平对 TTS 响度 / 音色 / 增益敏感：换音色或服务端增益变化即再次失准——治本须对绝对响度解耦（AGC 式归一化），而非只收窄绝对区间（该备选已否）。

## 业务影响面

- **固件（embedded2）**：`main/digital_human/dh_mouth_driver.c/.h`（自适应能量归一化）；主题源 `xiaozhi-esp32-scripts/make_human_assets/themes/paopao/theme.json` voice 行为区间并经 make_human_assets 重打包部署 `main/assets/xiaozhi/0/emote.bin`。
- **零影响**：上行聆听（AC-66/67）、`talk:start/stop` 二值激活、`dh_speak_synth_rms` REPL speak 合成路径数值、rig 引擎 voice 连续映射机制、包格式 / 双槽 / 热替换、服务端 / 移动端 / 打包工具链。

## 待裁定项与裁定记录（CHK/DEC，2026-11-11 用户「全按推荐」）

| 项 | 内容 | 裁定 |
| --- | --- | --- |
| CHK-1 | 范围：仅改下行口型能量预处理（MouthDriver）+ theme.json `voice` 区间；不动上行聆听（AC-66/67）、talk 二值激活、`dh_speak_synth_rms` 合成路径、服务端 / 移动端 / 打包工具 | 采纳（范围收紧） |
| DEC-1 | 归一化落点：A) MouthDriver 层（仅下行路径）／B) rig voice 通用层（牵连 REPL speak 合成路径） | A（影响面小、精准对应问题域） |
| DEC-2 | 归一化算法：A) 慢速峰值跟踪 `env_max=max(decay·env_max,rms); norm=rms/max(env_max,ε)` ／B) 滑动均值/标准差 z-score | A（简单、与现有包络正交、短句首包不过冲） |
| DEC-3 | theme `voice` 区间：归一化后固定 `rms_min=0/rms_max=1`，显式弃用 `bands` | 采纳（连续模式本就忽略 bands） |
| DEC-4 | 延迟线 `kMouthLatencyMs=60`：保持 60 ／下调 30~40 缓解滞后感 | 保持 60（滞后感主因已非阈值，不强行） |
| DEC-5 | 测试口径：host 单测（`test_digital_human_mouth_pipeline.cc`）+ QEMU IT-16 覆盖「低 RMS 归一化后开合饱满」+「跨响度高/低切换平滑」，既有 AC-20/55/66/67 复跑不回归 | 采纳 |

> 裁定结论已回写 `specs/specs/digital-human/specify/design.md` §13（执行口径）与对应设计份；确认区 `checklists.md` 本需求分节按「回写即删」纪律删除。机制详情见 design.md §13。
