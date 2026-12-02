# 需求规格：非流式 ASR Provider 退化停顿阈值上传（EOU 判停纠偏回流）

## 0. 需求元信息

- 变更来源：用户 2026-11-29 合并后真机日志暴露运行缺陷——`qwen3_asr_flash`（`InterfaceType.NON_STREAM`）被装配为 EOU 文本源，`_evaluate` 兼容分支调用其不存在的 `recognize([])` → `AttributeError: 'ASRProvider' object has no attribute 'recognize'` → `EOU_FALLBACK` 降级 → 既有静音阈值路径 → 二次识别。用户裁定原话：「1+2。3： 对于不支持流式的，退化到通过停顿阈值上传就行，」（「1+2」＝采纳助手诊断方案 1 装配门禁 + 方案 2 删除虚假兼容分支）。
- 类型：修改已有（同源缺陷回流，不新建组件）
- 关联需求：`20261129_single-asr-turn-end`（F-16 / AC-182 统一链路适用面收窄）
- 影响的聚合根 specs 清单：`specs/specs/xiaozhi-service/`（修改，唯一）
- 状态：进行中（③ IMPLEMENT；完工后由阶段 C 更新 `changes.md` 状态）
- 分支/变更：需求分支 `xiaozhi-esp32-eou-fix`，worktree `/home/leiyf/esp/xiaozhi-esp32-eou-fix`，基于 master `7c8dbcd6`

## 1. 原始需求

- 用户原话（合并后日志）：`[EOU_FALLBACK]-WARNING-EOU 推理异常，判停回退既有静音阈值路径: AttributeError: 'ASRProvider' object has no attribute 'recognize'`；`turn_end_decision={'should_end': False, 'reason': 'eou_error_fallback', ...}`；随后 `[ASR_TRIGGER]-检测到用户停止说话，准备调用 ASR（frames=96）`、`qwen3_asr_flash ... 400 UNSUPPORTED_FORMAT`（降级后二次识别）。
- 用户裁定：「1+2。3： 对于不支持流式的，退化到通过停顿阈值上传就行，」
  - 方案 1（采纳）：`connection.py` 装配门禁——只在 ASR provider 具备 `current_text()` 时装配 `TurnTakingArbiter`；否则不装配并打日志说明走静音阈值路径。
  - 方案 2（采纳）：删除 `_evaluate` 的 `recognize([])` 兼容分支（已无真实或测试对象实现它）。
  - 第 3 点裁定：非流式 provider（qwen3_asr_flash 等）退化到既有停顿阈值上传路径，不修其 400（属 provider 自身 API 问题，不在本需求范围）。

## 2. 需求内容

- F-16 正文与 AC-182 收窄「统一链路」适用面为**具备流式文本输出能力（`current_text()`）的 provider**（本地流式 `sherpa_streaming` / 云端流式 ASR）。
- 新增 AC-189：非流式 provider 不装配 EOU 仲裁器、不调用 `recognize()` 等不存在接口、上行音频退化既有 VAD 静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat`，零 `AttributeError` 降级与零 `EOU_FALLBACK` 告警。
- Provider 装配判据＝`current_text()` 接口存在性，provider 形态（本地/云端）不作为装配条件。

## 3. 影响面与不变量

- 仅 `xiaozhi-esp32-server` 服务端内部链路：装配层 `core/connection.py`、判停仲裁 `core/handle/turn_taking.py`、配套 pytest。
- 流式 provider 链路（本地流式/云端流式）行为零变更；非流式既有静音阈值上传行为零变更（只是不再误装 EOU）。
- 协议帧零变更、`startToChat` 签名零变更、设备端/移动端零改动、零 DDL、零 vp-config。
- qwen 的 400（`UNSUPPORTED_FORMAT: format is empty`）属其 dashscope API 请求问题，本需求不处理。

## 4. 根因归因（I-4.4.1）

- 设计取舍澄清 + 实现缺陷：AC-182「任何 provider 都走统一链路」未写明非流式 provider 的退化路径；实现层 `recognize([])` 兼容分支对只有 `speech_to_text` 的 provider 必然抛错。
- 非规范漏洞：现行 skill/总纲/基线无缺失或歧义条款（判定门禁＝接口存在性属本需求具体判据，非跨需求通用规范），按 I-4.6 准入判据不登记 feedback 候选，在此留归因。
