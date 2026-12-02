# 20261123_fire-red-asr 原始需求

## 1. 需求元信息

- **需求 ID**：`20261123_fire-red-asr`
- **创建时间**：2026-11-23
- **提出人**：用户（会话对话）
- **主组件（聚合根）**：`xiaozhi-service`（就地位移增量，不新建组件）
- **影响子工程**：`xiaozhi-esp32-server`（仅 server；设备端 / 移动端 / 协议 / DB 零改动）
- **需求分支**：`xiaozhi-esp32-xiaozhi-service`（worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`，复用既有已合并分支 fast-forward 到主干 `1bab9997`）

## 2. 原始需求（原文留档）

用户在「ASR 识别结果太差，有没有优化方案」会话中多轮讨论后拍板：

> 那选 FireRedASR-AED-Large int8 试试

背景与选型结论（AI 三轮取证呈报，用户逐轮确认）：

1. 现状：`selected_module.ASR = SherpaASR`（本地 SenseVoice int8 ONNX，`greedy_search`、2 线程），中文精度天花板低，是"识别差"的主因；`data/.config.yaml` 的 VAD `min_silence_duration_ms: 200` 切句过碎为次要因素。
2. 云端方案（Qwen3-ASR-Flash，key 已配）与本地方案（FireRedASR-AED-Large int8，sherpa-onnx ≥1.10.45 官方支持）均呈报；用户在"换 FireRedASR 试试"与"没有更优秀的模型了吗"两轮追问后明确选**本地 FireRedASR-AED-Large int8**。
3. 用户拍板「按此执行」时的四项夹带决定（全部确认，含第 2 条 VAD 调参）：
   - ① 模型下载：ModelScope 拉 `csukuangfj/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16`（约 2GB）到 `models/`，二进制不入 git；
   - ② VAD `min_silence_duration_ms` 200 → 600ms；
   - ③ provider 推理线程 2 → 4；
   - ④ 保留 SenseVoice（SherpaASR）配置作回退，EOU（FireRedChatEOU）增量识别仍走 SenseVoice 不受影响。

## 3. 业务影响面

- **服务端**：`core/providers/asr/sherpa_onnx_local.py` 新增 `fire_red_asr` 模型分支；配置模板 `config.yaml` 新增 FireRedASR 段；运行配置 `data/.config.yaml` 切换 `selected_module.ASR` 与 VAD 静音阈值（运行期配置不入库）。
- **协议 / DB / 设备端 / 移动端**：零改动——识别结果仍经既有 file-based artifacts → `startToChat` 既有链路，接口契约、表结构、报文零变化。
- **回退**：改回 `selected_module.ASR: SherpaASR` 即恢复原行为（配置驱动）。

## 4. 未知项与假设

- **U-1**：FireRedASR-AED int8 在本机 CPU 上的单句识别耗时（RTF）未实测——假设短句交互场景延迟可接受；实现期以识别耗时日志留证，超预期则回到会话重新选型（云端 Qwen3-ASR-Flash）。
- **U-2**：模型文件经 ModelScope 可获取性——假设与 HuggingFace 同源镜像可用；不可达时改 HuggingFace 直链或人工分发（用户离线放 `models/`）。
- **U-3**：sherpa-onnx `from_fire_red_asr` API 在 1.12.29 的签名以实现期 `import` 探测为准（ Encoder/Decoder/tokens 三件套已核实为该版本支持形态）。
