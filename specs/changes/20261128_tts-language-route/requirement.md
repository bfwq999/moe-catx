# 需求规格：TTS 按语言自动路由（增加语言路由配置）

## 0. 需求元信息

- 变更来源：用户实测反馈「语音生成成功: I thought you were gone for good — you left so fast, and I was still waiting to hear what kind of story you wanted. Anyway, I'm here. What are we doing this evening?，重试0次 这英语生成的不标准，当前使用的是英语，估计是tts并没有使用英语的语音模型」；经根因排查确认 LLM 输出语言由设备 hello 上报的 `language=en` 驱动、TTS 实例则固定为中文 Kokoro v1.1-zh 音色，两条链路解耦。用户拍板方案 B「按语言自动路由，增加一个语言路由配置」，并确认按方案预览落盘。
- 类型：修改已有（同源增量，不新建组件）
- 关联需求：`20261121_ai-settings-relocate`（设备上报语言驱动 prompt）、`20261113_tts-stream`（TTS 链路）、`20261115_xiaozhi-role`（角色音色映射）
- 影响的聚合根 specs 清单：`specs/specs/xiaozhi-service/`（修改）
- 状态：进行中（SPEC 设计出口待裁定；完工后由 implement 阶段 C 更新 `changes.md` 状态）
- 分支/变更：需求分支 `xiaozhi-esp32-xiaozhi-service`（复用同名已合并 worktree，`/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`，基线 master `11c61c7f`）

## 1. 原始需求

- 用户原话①：「语音生成成功: I thought you were gone for good — you left so fast, and I was still waiting to hear what kind of story you wanted. Anyway, I'm here. What are we doing this evening?，重试0次 这英语生成的不标准，当前使用的是英语，估计是tts并没有使用英语的语音模型」
- 用户原话②：「B 按语言自动路由，增加一个语言路由配置。」
- 用户原话③：「推荐」（对方案预览的落盘授权确认）

## 2. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| `xiaozhi-service` F-27 / AC-176~181（新增） | 服务端 TTS 实例选择链路 | 能力新增 | 中：选错 provider 会让英文仍走中文音色、或中文路径被误改 | 增加语言→TTS 配置映射；中文默认路径保持既有零回归；未命中/关闭时回落既有配置 |
| `xiaozhi-service` F-24（语言上报，20261121_ai-settings-relocate） | 设备 hello 上报语言 | 复用既有 | 低：只是新增一个消费方 | 语言既驱动 LLM 输出语言、现再驱动 TTS 路由，不新增上报字段、不改协议帧 |
| `xiaozhi-service` F-20（角色音色映射） | 角色 VOICE_MAP 叠加 | 顺序约束 | 中：路由选中 provider 后角色音色须仍生效 | 先按语言选 provider，再在该 provider 内做角色音色覆盖 |
| 服务端配置（`data/.config.yaml`） | 新增语言路由配置段 | 配置新增 | 低：缺省关闭时行为零变化 | 不引入数据库表、不调平台配置接口、不新增密钥（英文 provider 复用已有百炼凭证） |
| 设备端 / 移动端 | 无改动 | 零影响 | 无 | 路由发生在服务端连接初始化，协议帧与设备/App 侧零变更 |

## 3. 未知项与假设

- U-1 原文未定义「按语言」的判据来源；假设：取设备 hello 帧已上报的 `language`（会话级确定），不做逐句文本检测（避免中英混说时音色频繁跳变）；影响 AC-177/AC-178；验证方式：CHK-12 拍板 + pytest 注入 hello 帧断言路由结果。
- U-2 原文未定义中英混说时的路由；假设：按会话语言整体路由，一句内不切换实例；影响 AC-178；验证方式：pytest 单连接多轮播报断言实例不变。
- U-3 原文未定义未上报/非法语言的回退；假设：回落默认 TTS（既有 `KokoroMisakiTTS`），保证旧固件零回归；影响 AC-177；验证方式：pytest 缺字段/非法值两场景。
- U-4 原文未指定英文 provider；**终稿（用户 2026-11-28 纠偏拍板候选 A）**：使用**本地离线 Kokoro v1.0 多语言**（`sherpa_onnx` provider + 仓库内 `models/kokoro-multi-lang-v1_0/` 权重 + 英文音色 sid），不选云端 `Qwen3TTS`（已推翻）、不选需代理的 EdgeTTS、不选无英语音色的本地 Kokoro v1.1-zh；影响 AC-180；验证方式：配置静态断言 + 本地真实合成实跑（零凭证依赖、无 `SKIPPED(env)` 豁免）。
- U-5 原文未定义配置形态；假设：新增独立 `tts_language_route` 配置段（`enabled` + `default` + `routes` 映射），不改 `selected_module.TTS` 既有语义；影响 AC-176；验证方式：DEC-6 拍板 + pytest 配置解析。
