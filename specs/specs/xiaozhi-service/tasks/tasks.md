# 任务清单（在途需求分节）：xiaozhi-service

> 执行分支（组件级复用）：worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`（分支 `xiaozhi-esp32-xiaozhi-service`）。
> 当前在途：20261123_fire-red-asr（F-25·T57~T62）；20261121_ai-settings-relocate 已交付待合并（其 worktree 另在 xiaozhi-esp32-moecat-ai）。
> 任务六要素：目标 / 输入 / 输出 / 不变量 / 验收(回链 AC) / 文件范围+owner / 验证命令。

## 历史交付（按时间倒序）
- 2026-11-29 交付归档：20261129_wake-response-policy（F-13 分档反转·T88~T91，实现提交 3d252c87）——唤醒回应分档：非久别（含播放中打断快照）实时"我在"零 LLM、久别大模型简短；分节按 ③ IMPLEMENT 阶段 C 口径清除（任务历史查 git，任务→AC→证据快照见 `specs/specs/xiaozhi-service/review/20261129_wake-response-policy-delivery.md`）。
- 2026-11-17 交付归档：20261116_role-prompt（F-22/F-23·T-35~T-45，提交 909a51df/3b15dcf6/00502ead/85e7a7ac/acc81a58）——角色自定义提示词目录形态 + 机器人称呼全链（DDL/bind/OTA+WS 双通道/身份句/mobile 表单/esp-sr MultiNet 称呼唤醒）；分节按 ③ IMPLEMENT 阶段 C 口径清除（任务历史查 git，任务→AC→证据快照见 `specs/changes/20261116_role-prompt/review/`）。
- 2026-11-16 归档对账补录：20261114_emoji-ambient-link（F-17·T-13~T-16，提交 cc9e335d）、20261114_full-duplex-voice（F-18·T-17~T-24，提交 d945f7b6/15623ce1/47125af3）、20261115_xiaozhi-role（F-19~F-21·T-25~T-34，提交 93ea3290）——三者均已实现并合并主干，任务分节按 ③ IMPLEMENT 阶段 C 口径清除（任务历史查 git）。F-17 证据快照补录 `specs/changes/20261114_emoji-ambient-link/review/`；F-18 证据快照见 `specs/changes/20261114_full-duplex-voice/review/20261115-full-duplex-voice-delivery-evidence.md`（含 moE 板补做 §8）；xiaozhi-role 交付记录见 `changes.md` 该行。
- 2026-11-14 交付归档：20261113_asr-eot（F-16）等三需求（代码已提交 master T-07~T-12；本组件 SPEC 过程件收口待补）。


> 〔2026-11-19 交付归档：本分节任务全部完成，按 ③ IMPLEMENT 阶段 C 口径清除；任务→AC→证据快照见 `specs/changes/20261118_wakenet-switch/review/20261118-wakenet-switch-delivery-evidence.md`，任务历史查 git。〕

## 20261121_ai-settings-relocate AI 设置语言化（聊天输出语言全链路）
本需求目标：语言（zh/en）由移动端选择 → 设备 NVS 持久化 → hello 帧上报 → 服务端按设备渲染 agent-base-prompt.txt 的 {{language}} 占位符约束大模型回答语种；方言端点/清单删除；服务端零存储
本需求独立验证：清单端点返回两项三字段 + 设置语言写入设备 NVS 并回填 + 按设备语言渲染 prompt（zh/en/缺失/非法四态）+ t_devices 无 language 列
- [x] T46 [P] 新增语言定义单文件 data/ai_languages.json（两项：id/zh,en + name/中文,英文 + icon/语言图标 asset id；读取单点模块含缺文件回退空清单与坏 JSON 不抛异常）
  - 输入: data-model.md §7.3 字段约束（id/name/icon 三项）；输出: 文件 + 读取模块（server 内单点）；不变量: 零 DDL 零 t_devices 变更、缺文件不抛异常；验收点: ↔ AC-139 前置；文件范围: 允许 xiaozhi-esp32-server/core/api/ 下新增语言模块与 data/ai_languages.json、禁止改 models.py/migrations/；验证命令: cd xiaozhi-esp32-server && python -m pytest tests/test_ai_languages.py -q（先写测试确认失败再实现）
  - 依赖: 无
- [x] T47 [P] 新增清单端点 GET /xiaozhi/ai/languages（Bearer 鉴权 + 统一响应体 {ok,data}，返回 T46 文件清单）
  - 输入: T46 读取模块；输出: HTTP 端点；不变量: 错误码不新增（沿既有 INVALID_PARAM/鉴权口径）、零业务态缓存；验收点: ↔ AC-139 前置（清单两项三字段）；文件范围: 允许 xiaozhi-esp32-server/core/http_server.py 或 core/api/ 下路由注册与 handler、tests/；验证命令: python -m pytest tests/test_ai_languages.py tests/test_ai_settings.py -q
  - 依赖: T46
- [x] T48 [P] 删除方言端点 POST /xiaozhi/ai/settings/dialect（handler/路由/枚举 DIALECT_VALUES/对应测试全部移除，不做向后兼容）
  - 输入: CHK-5 裁定（直接删除）；输出: 端点与测试零残留；不变量: 其余 AI 设置端点（volume/brightness/rgb）零改动；验收点: ↔ F-4 废止口径 + grep dialect 零残留；文件范围: 允许 xiaozhi-esp32-server/core/api/ai_settings_handler.py、core/http_server.py 路由段、tests/test_ai_settings.py 方言用例；验证命令: grep -rn "dialect" xiaozhi-esp32-server/core/ xiaozhi-esp32-server/tests/ 计数为 0 且 python -m pytest tests/test_ai_settings.py -q
  - 依赖: 无
- T47a/T48a 单测随 T46~T48 同任务产出（测试名带 AC 号或 CHK 编号，先红后绿）
- [x] T49 [P] 设备 hello 协商帧解析新增 language 字段（取值 zh/en，非法值忽略并记日志）存入按设备连接上下文
  - 输入: CHK-1 裁定（hello 帧携带）；输出: 连接上下文按设备持有 language；不变量: 服务端零落库零落盘、字段缺失不报错、多设备上下文互不串扰；验收点: ↔ AC-139、AC-143；文件范围: 允许 xiaozhi-esp32-server/core/connection.py（hello 解析段）、tests/；验证命令: python -m pytest tests/test_connection_language.py -q（先写失败）
  - 依赖: 无
- [x] T50 prompt 渲染 {{language}} 取值来源改写：设备上报值优先 → 全局 TTS 配置兜底 → 非法/缺失回退中文
  - 输入: T49 上下文 + prompt_manager.py 既有占位符渲染；输出: 渲染结果按设备语言；不变量: 渲染结果无 {{language}} 残留、不抛异常、兼容未上报语言的老设备；验收点: ↔ AC-139、AC-140、AC-141；文件范围: 允许 xiaozhi-esp32-server/core/utils/prompt_manager.py（language 取值段）、tests/test_agent_prompt_render.py 追加用例；验证命令: python -m pytest tests/test_agent_prompt_render.py -q
  - 依赖: T49
- [x] T51 聚合端点 GET /xiaozhi/ai/settings 响应增 language 字段（从连接上下文读设备语言，随 volume/brightness/rgb 同体返回；设备不可达时该字段为未知态语义）
  - 输入: CHK-2/CHK-6 裁定；输出: 聚合响应含 language；不变量: 既有三字段形状零变更、错误码不新增；验收点: ↔ AC-10 读取段、AC-143；文件范围: 允许 xiaozhi-esp32-server/core/api/ai_settings_handler.py（聚合取值段）、tests/test_ai_settings.py；验证命令: python -m pytest tests/test_ai_settings.py -q
  - 依赖: T49
- [x] T52 语言设置端点（POST /xiaozhi/ai/settings/language）：校验 zh/en（非清单值 INVALID_PARAM 零写入）→ 转发 device.set_language 工具调用 → 设备确认值回填响应 data
  - 输入: server-api §1.15 + embedded2-api §1.25 契约；输出: 端点 + 转发链路；不变量: 服务端不持久化语言值、复用既有设备通道零协议新增、设备离线返回失败态响应体；验收点: ↔ AC-10、AC-12、AC-143；文件范围: 允许 core/api/ai_settings_handler.py、core/providers/tools/device_mcp/ai_settings_fetch.py 或同等转发模块、tests/；验证命令: python -m pytest tests/test_ai_language_set.py -q
  - 依赖: T47, T51
- [x] T53 服务端零存储静态断言 + IT-19 集成测试类落地（四段：清单两值三字段/设置写入 NVS 回填/渲染四态/零存储 grep 断言），测试类名回填 integration-test.md IP-19/IT-19
  - 输入: integration-test.md IP-19 定义；输出: *IT 测试类 + 回填；不变量: 断言条数不少于设计四段；验收点: ↔ IT-19 全部断言；文件范围: 允许 xiaozhi-esp32-server/tests/ 新增 IT 类、specs/specs/xiaozhi-service/specify/integration-test.md 回填段；验证命令: python -m pytest tests/ -k language -q
  - 依赖: T50, T52
- [x] T54 [P]（固件 xiaozhi-esp32-embedded2）NVS 新增 language 键读写封装 + 开机恢复装载（字符串 zh/en，与音量/亮度键同域同构）
  - 输入: embedded2-api §1.25；输出: NVS 读写 + 开机恢复；不变量: 键长静态断言沿既有模式、坏值回退默认 zh、重启后仍生效；验收点: ↔ §1.25 NVS 段；文件范围: 允许 xiaozhi-esp32-embedded2/main/ 下设置项存储模块（套 sound_volume 同构文件）、host 测试；验证命令: cd xiaozhi-esp32-embedded2 && host 单测命令（按该工程 AGENTS.md）+ idf.py build 退出码 0
  - 依赖: 无
- [x] T55 [P]（固件）新增 device.set_language MCP 工具（入参校验 zh/en，写 NVS 并返回确认值；非清单值拒绝）
  - 输入: T54 存储封装；输出: MCP 工具注册与处理；不变量: 拒绝非法值不写 NVS、响应确认值与 NVS 一致；验收点: ↔ AC-12 设备端段；文件范围: 允许 xiaozhi-esp32-embedded2/main/ MCP 工具注册段与设置项处理文件；验证命令: host 单测 + idf.py build
  - 依赖: T54
- [x] T56 [P]（固件）hello 协商帧新增 language 字段上报（读 NVS 当前值随协商帧发出；键缺失时不携带该键）
  - 输入: T54 存储封装；输出: 协商帧携带 language；不变量: 帧 JSON 其余字段零变更；验收点: ↔ AC-139 设备端段；文件范围: 允许 hello 组包模块（套既有协商帧构造文件）；验证命令: host 单测 + idf.py build
  - 依赖: T54
- 批次排布：批1 = T46~T53（服务端）与 T54~T56（固件）两工程并行（文件范围物理隔离）；依赖顺序：T46/T47/T48/T49/T54 并行 → T50/T51/T55/T56 → T52 → T53

## 20261123_fire-red-asr 本地 ASR 引擎 FireRedASR 化
本需求目标：本地 ASR 主选换 FireRedASR-AED-Large int8（provider 加 fire_red_asr 分支 + 模型离线分发 + num_threads=4）+ VAD min_silence 200→600ms；SenseVoice 保留回退、EOU 增量识别解耦零回归；仅 server，协议/DB/设备端/移动端零改动
本需求独立验证：selected_module.ASR=FireRedASR 装配出 fire_red_asr provider 并对 16k 中文 wav 产出非空文本 + 切回 SherpaASR 零回归 + VAD 600ms 生效 + EOU 既有测试零新增失败
- [x] T57 [P] 模型资产就位：ModelScope 下载 csukuangfj/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16 三件套（encoder/decoder int8 ONNX + tokens.txt，约 2GB）到运行环境 `models/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16/`（主工作区，二进制不入库；worktree 测试经环境变量指向或软链接）
  - 输入: 用户拍板（模型下载授权）+ requirements 既有 modelscope==1.32.0；输出: 三件套文件在位；不变量: 不进 git、不改 requirements；验收点: ↔ AC-150 前置（模型在位）；文件范围: 仅 models/ 目录（gitignore），禁改仓库文件；验证命令: ls 模型目录三件套 + 文件大小 > 0
  - 依赖: 无
- [x] T58 [P] provider 新增 fire_red_asr 分支：`core/providers/asr/sherpa_onnx_local.py` 支持 `model_type=fire_red_asr`（`sherpa_onnx.OfflineRecognizer.from_fire_red_asr(encoder, decoder, tokens, num_threads)`）+ num_threads 从 config 读取（缺省 2 保持 SenseVoice 兼容）+ 模型三件套缺失初始化抛错（错误信息含模型目录与下载指引，不隐式回退、不启动期自动下载）
  - 输入: design §3.10 已裁定口径（DEC-1 载体=加分支、DEC-2 num_threads=4 由配置给、CHK-1 失败形态）；输出: fire_red_asr 装配可用；不变量: 既有 sense_voice/paraformer 分支行为零回归、speech_to_text 返回值语义/artifacts 链路零改动、不引新依赖；验收点: ↔ AC-150、AC-151；文件范围: 允许 core/providers/asr/sherpa_onnx_local.py、禁改其它 provider/connection/handle；验证命令: cd xiaozhi-esp32-server && python -m pytest tests/test_fire_red_asr.py -q（先写失败再实现）
  - 依赖: 无
- [x] T59 [P] 配置模板更新：config.yaml 新增 `ASR.FireRedASR` 段（type: sherpa_onnx_local / model_type: fire_red_asr / model_dir: models/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16 / output_dir: tmp/ / num_threads: 4；selected_module.ASR 默认保持 SherpaASR 不动）+ `VAD.SileroVAD.min_silence_duration_ms` 200→600（注释同步说明）
  - 输入: design §3.10 配置口径（CHK-2/CHK-3 已裁定）；输出: 模板两处配置就位；不变量: 模板 selected_module 不切、既有配置段零改动；验收点: ↔ AC-151、AC-152 落点；文件范围: 允许 xiaozhi-esp32-server/config.yaml、禁改 data/.config.yaml（运行期不入库）；验证命令: python -c yaml.safe_load 校验模板可解析 + pytest T60 配置断言
  - 依赖: 无
- [x] T60 逐 AC 单测（实现任务之前先写、确认失败）：tests/test_fire_red_asr.py——①装配段（FireRedASR/SherpaASR/非法 model_type 三态，↔AC-151）②模型缺失抛错含指引文案（↔AC-150，构造临时空目录）③VAD 600ms 装配生效与 <600ms 短停顿不切句（↔AC-152，合成节拍音频）④真实模型推理档（模型在位 ⇒ 16k 中文 wav 非空中文文本；缺失 ⇒ SKIPPED(env)，↔AC-150，DEC-3 口径）⑤EOU 解耦段（主选切换后 EOU 增量识别仍装配 SenseVoice 目录，↔AC-153）
  - 输入: T58/T59 产出 + integration-test.md IP-21；输出: 带 AC 号测试方法全绿；不变量: 不删题不降断言、失败不造假通过；验收点: ↔ AC-150~AC-153；文件范围: 允许 xiaozhi-esp32-server/tests/test_fire_red_asr.py（新增）、禁改既有测试文件；验证命令: cd xiaozhi-esp32-server && python -m pytest tests/test_fire_red_asr.py -q
  - 依赖: T58, T59
- [x] T61 IT-21 集成测试落地与回填：装配→VAD→识别→startToChat 链路 + EOU 解耦断言（测试类名回填 integration-test.md IP-21/IT-21），并跑 EOU 既有测试基线零新增失败（↔AC-153）
  - 输入: integration-test.md IP-20 四段；输出: *IT 测试类 + 回填 + EOU 基线结论；不变量: 断言条数不少于设计四段、装配同构（真实 provider 装配路径）；验收点: ↔ IT-20 全部断言；文件范围: 允许 xiaozhi-esp32-server/tests/（新增 IT 类）、specs/specs/xiaozhi-service/specify/integration-test.md 回填段；验证命令: cd xiaozhi-esp32-server && python -m pytest tests/test_fire_red_asr.py -q && python -m pytest tests/ -k eou -q
  - 依赖: T60
- [x] T62 运行配置切换与冒烟（合并后主干执行）：主工作区 data/.config.yaml 切 selected_module.ASR: FireRedASR + VAD 600（运行期配置不入 git，交用户确认后由 AI 修改）+ 启动冒烟验证识别链路可用与识别耗时日志（U-1 留证）
  - 输入: 合并后主干代码 + 模型在位；输出: 运行环境主选生效；不变量: 不动其它运行配置、回退路径（改回 SherpaASR）可用；验收点: ↔ AC-151 运行态 + U-1 耗时留证；文件范围: 仅 data/.config.yaml（gitignore）；验证命令: 主工作区启动日志无装配错误 + 识别耗时日志产出
  - 依赖: 交付闸门合并主干后
- 可并行组：{T57, T58, T59}；依赖顺序：T57/T58/T59 并行 → T60 → T61 →（合并后）T62

**执行记录（阶段 B/C，2026-11-23）**：

- T57 完成：模型三件套经 ModelScope Python API 下载至主工作区 `models/sherpa-onnx-fire-red-asr-large-zh_en-2025-02-16/`（encoder.int8 1233MB / decoder.int8 425MB / tokens.txt + test_wavs），不入 git。
- T58 完成（commit `2fae525d`）：fire_red_asr 分支 + num_threads 配置化 + model_type 白名单校验 + 缺失抛错含指引。
- T59 完成（commit `3181b825`）：模板 FireRedASR 段 + VAD 600ms。
- T60/T61 完成（commit `985a4a21`）：12 例全绿（真实模型档经 `XIAOZHI_FIRE_RED_ASR_MODEL_DIR` 实跑）；全量回归 39 项失败/错误集合与主干基线逐条一致（零新增回归）。
- **U-1 实测留证（重要）**：脱离 pytest 独立基准，8.83s 中文音频（嘈杂课堂场景，转写文本完美）RTF≈1.34（4 线程）/ 1.52（8 线程，无增益，机器 load 3.7）；即典型 1~2s 短句识别耗时约 1.5~3s——**精度大幅优于 SenseVoice，但 CPU 延迟贵，交互手感偏慢**；升级条件已触发，主选取舍（本地精度 vs 云端延迟）留用户在 T62 验收时裁定（回退=改回 SherpaASR，云端=selected_module 切 Qwen3ASRFlash，均已就绪）。
- T62 完成（合并后主干执行）：`data/.config.yaml` 已切 `selected_module.ASR: FireRedASR` + VAD 600ms（运行期不入 git）；按服务真实装配链 `initialize_asr` 冒烟通过——FireRedASR 装配 6.9s（模型加载）、8.83s 中文音频识别 9.9s、转写文本完美（U-1 留证：RTF≈1.12）。回退路径可用：改回 `SherpaASR` 或切 `Qwen3ASRFlash` 均为纯配置操作。

## 20261124_self-echo-loop 回声自打断死循环治理
本需求目标：治「tts stop 后回声尾被服务端误识别成用户语音 → 同句重播死循环」与「打断后上行静音」——服务端回声窗（AC-164）+ barge-in 第六道闸（AC-165）+ tts stop 幂等与三案埋点（AC-166）；板级三案归 board-moe 分节 T40~T44。
本需求独立验证：服务端 pytest（窗内不提交/窗外正常提交 + 全量回归零新增失败）+ 固件 host ctest（第六闸 + stop 幂等全绿）+ board-moe 构建/静态断言全绿；真机三项为运行级条件项（SKIPPED(env) 不判 FAIL）。
- [x] T63 服务端回声窗单测（先写先红）：tests/test_echo_window.py——①窗内注入语音帧断言不置 client_have_voice、不提交 stt ②窗满后注入正常起话轮提交 ③窗内帧照常进 asr_audio（AC-158 口径）④常量 1200ms（DEC-1）。验收点 ↔ AC-164 / IT-24①；文件范围：允许 xiaozhi-esp32-server/tests/test_echo_window.py（新增），禁改既有测试；验证命令：cd xiaozhi-esp32-server && python -m pytest tests/test_echo_window.py -q。依赖：无
- [x] T64 服务端回声窗实现（↔AC-164）：connection.py tts stop 分支记录时刻；silero.py IsVad 置 client_have_voice 前按「now - last_tts_stop < ECHO_WINDOW_MS(1200)」门控（DEC-2 仅压起音边沿）。不变量：帧不丢弃、协议零变更、abort 清理零变更；验收点 ↔ AC-164；文件范围：允许 core/providers/vad/silero.py、core/connection.py，禁改 asr_audio 缓冲与 abort 清理；验证命令：pytest tests/test_echo_window.py -q && pytest tests/ -q（零新增失败）。依赖：T63
- [x] T65 固件第六道闸纯函数 + host 单测（先写先红）：barge_in_gate.h ShouldTriggerBargeIn 扩第六参数 echo_corr_peak（≥kEchoCorrBlockThreshold(0.5f) 拦截；无信号传 0＝放行语义不变）+ 既有五道门用例零回归。验收点 ↔ AC-165 / IT-24②；文件范围：允许 main/xiaozhi/include/barge_in_gate.h、test/xiaozhi/；验证命令：embedded2 host ctest 门控组。依赖：无
- [x] T66 相关峰值接线 + 三案埋点（↔AC-165/AC-166③，依赖 board-moe/T42）：xiaozhi_app 经既有 codec 访问链取 LastEchoCorrPeak() 传第六参数；埋点——上行批峰值周期日志、AFE 输出帧峰值日志（afe_audio_engine.cc）、mic_slot 状态（板级 T43 落）。文件范围：允许 main/xiaozhi/xiaozhi_app.cc、main/audio/afe_audio_engine.cc，禁改 board_moe 组件；验证命令：host ctest 全绿 + XIAOZHI_BOARD=moe idf.py -B build_moe build 退出码 0。依赖：T65, board-moe/T42
- [x] T67 固件 tts stop 幂等 + host 单测（先写先红，↔AC-166 / IT-24④）：OnTtsMessage stop 分支幂等化——output_started_ 已 false 不重复 StopOutput/listen start；kRelisten 已发不重发。不变量：首次 stop 零变更、abort 往返零变更；文件范围：允许 main/xiaozhi/xiaozhi_app.cc（stop 分支）、test/xiaozhi/；验证命令：host ctest 全绿 + moe 构建退出码 0。依赖：无
- [x] T68 IT-24 落地回填 + 全量回归：服务端 pytest 全量 + 固件 host ctest 全量 + moe 构建；测试类回填 integration-test.md IT-24；真机三项（不同句重播/零误 abort/打断后可提交）登记条件项交用户复测。文件范围：允许 integration-test.md（回填段）、server tests/、embedded2 test/；验证命令：server pytest 全量 + embedded2 host ctest 全量。依赖：T64, T66, T67
- 可并行组：{T63, T65, T67}（T67 与 T66 同文件，T67 先做）；依赖顺序：T63→T64；T65→T66→T68；T67→T68



## 20261128_speaking-half-duplex-wake 播报期回退半双工 + 唤醒词本地打断
本需求目标：撤销 F-18 播报期全双工上行与 AFE wakenet 打断，改为播报期无条件抑制上行 + 板级裸麦 wake 打断
本需求独立验证：moe/QEMU 播报期上行帧计数 = 0、思考期 > 0；播报期唤醒词命中 → abort(wake_word_detected)+tts stop；host ctest + moe 构建全绿
- [x] T69 上行门控反转——纯函数 `ShouldSuppressUplink` 改为无条件按 `playing_` 抑制（删 `aec_capable` 放行参数语义），调用点去掉 `XIAOZHI_AEC_CAPABLE` 分支（↔AC-170、AC-171）。不变量：思考期 `playing_=false` 放行不变、半双工防回声自打断语义不变；文件范围：允许 `components/framework/device/audio_uplink_gate.h`、`main/xiaozhi/xiaozhi_app.cc`；验证命令：`./test/run_all_host_tests.sh codec` + `XIAOZHI_BOARD=moe idf.py -B build_moe build`；依赖：无
- [x] T70 门控 host 用例改写（先红后绿）——`test/codec/test_aec_uplink_gate.cc` 断言「播报期 playing=true 不论 AEC 能力一律抑制、思考期 playing=false 放行」，先跑确认失败再随 T69 转绿（↔AC-170、AC-171、AC-174）。文件范围：允许 `test/codec/test_aec_uplink_gate.cc`、`test/codec/CMakeLists.txt`；验证命令：`./test/run_all_host_tests.sh codec`；依赖：无（先写）
- [x] T71 删 AFE 唤醒 barge-in 链路——`xiaozhi_app.cc/.h` 删 `OnAfeWakeBargeIn` 注册与 `barge_in_pending_` 消费路径、播报期停喂 AFE 引擎（对象保留不销毁），清除 AFE barge-in 相关日志锚点（↔AC-172/174）。不变量：AFE 引擎对象生命周期与思考期喂数不变、`barge_in_gate.h` 纯函数资产不删；文件范围：允许 `main/xiaozhi/xiaozhi_app.cc`、`main/xiaozhi/include/xiaozhi_app.h`；验证命令：moe 构建 + 静态 grep（无唤醒回调注册点）；依赖：T69
- [x] T72 门控资产保留核验——确认 `barge_in_gate.h` 五道门 + 第六道闸纯函数/常量与 `test/codec/test_barge_in_abort.cc` 既有 host 用例保留资产化、不再喂播报判定（↔AC-174）。文件范围：允许（核验不改）`main/xiaozhi/include/barge_in_gate.h`、`test/codec/test_barge_in_abort.cc`；验证命令：`./test/run_all_host_tests.sh codec` + grep 纯函数定义；依赖：T71
- [x] T73 板级唤醒收敛入口恢复——播报期唤醒命中改走 `abort(wake_word_detected)` + 本地反馈 + `listen.detect` 上报 + 重走 StartChat（复用待机唤醒链路，与 wake/T61 对接），单轮至多打断一次兜底（↔AC-172、AC-173）。不变量：会话侧状态机收敛入口唯一、不新增协议帧类型；文件范围：允许 `main/xiaozhi/xiaozhi_app.cc`、`main/application.cc`（与 wake/T61 同文件协调，串行）；验证命令：moe 构建 + 日志锚点静态断言；依赖：T71、wake/T61
- [x] T74 IT-25 落地回填 + 全量回归——按 IP-25 五段断言回填测试类：①播报期上行帧计数=0/tts stop 后>0（host+日志静态）②唤醒命中帧序列（服务端 pytest）③静态 grep ④host ctest 全量+服务端 pytest 全量 ⑤QEMU 连带（qemu/T16）；真机唤醒打运行级条件项登记（↔IP-25/IT-25、AC-170~174）。文件范围：允许 `specs/specs/xiaozhi-service/specify/integration-test.md`（回填段）、`xiaozhi-esp32-server/tests/`（若需新增 abort reason 断言）；验证命令：host ctest 全量 + server pytest 全量 + moe 构建；依赖：T70、T71、T72、T73、qemu/T16
- 可并行组：{T70, T71}（T70 测试文件、T71 应用文件不重叠）；依赖顺序：T70→T69（先红后绿）、T69→T71→T72→T73、T73+QEMU/T16→T74


## 20261129_single-asr-turn-end provider 无关统一链路（ASR 文本 → EOU → 直送）
本需求目标：判停从「两段识别（小模型增量识别中间文本 → EOU → 主 ASR 再识别）」改为 provider 无关统一链路「ASR 输出文本 → EOU 判停 → 说完直送同一份文本」；本地新增流式 provider（`sherpa_streaming`，逐帧 state 增量、不全量重识别），原 provider 保留并接统一链路；删除 `incremental_asr`；云端 S2S 本期排除；仅 server，协议/DB/设备端零改动
本需求独立验证：真实判停仲裁器 + 替身 ASR/EOU 的 pytest（长句不切、停顿零提交、判停文本=送大模型文本、每帧只喂一次、撤回续喂不重置 state、EOU/空文本失败路径、原 provider 在位、S2S 不经 EOU）+ 既有 EOU 测试零新增失败；流式真实模型档按 `models/` 在位与否 SKIPPED(env)
编码前必读：`specs/specs/xiaozhi-service/specify/`（spec.md F-16/AC-89/91/94/182~188、design.md §3.18、xiaozhi-esp32-server-api.md §1.18、integration-test.md IP-27/IT-27）+ `xiaozhi-esp32-server/AGENTS.md`（异步优先/Provider 可插拔/测试隔离门禁）

- [x] T75 [P] 流式 ASR provider 单测（先写先红）：`tests/test_sherpa_streaming.py`——①`type: sherpa_streaming` 经 `create_instance` 装配出 provider、interface_type 与配置读取（↔AC-182 前置）②逐帧 `feed_frame` 喂入计数=帧数、`current_text` 单调增长不回退、同一话轮 state 跨帧复用不重建（↔AC-184）③模型文件缺失时初始化抛 FileNotFoundError 含下载指引（零联网不隐式下载，↔design §3.18 失败传播）④真实模型档：模型在位则 16k 中文 wav 逐帧喂入得非空中文文本、缺失则 SKIPPED(env)（↔AC-182）；替身 `sherpa_onnx.OnlineRecognizer`，不加载真实权重、不占端口。验收点 ↔ AC-182/AC-184；文件范围：允许 `xiaozhi-esp32-server/tests/test_sherpa_streaming.py`（新增）、禁改既有测试；验证命令：`cd xiaozhi-esp32-server && python -m pytest tests/test_sherpa_streaming.py -q`（先红）
  - 依赖：无
- [x] T76 新增流式 ASR provider 实现：`core/providers/asr/sherpa_streaming.py`——`ASRProvider` 继承 `ASRProviderBase`，`interface_type` 取本地流式语义；`sherpa_onnx.OnlineRecognizer.from_transducer` 加载 `models/sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30/`（encoder/decoder/joiner int8 + tokens，缺失抛错含指引、零自动下载）；按会话持 `OnlineStream`（`feed_frame` 逐帧 `accept_waveform` + `decode_stream` 得累计文本），`reset_stream` 开新话轮；`speech_to_text` 走基类 artifacts 契约（S2S 不接本 provider）。不变量：既有 provider 零改动、不引新 pip 依赖、运行期零联网；验收点 ↔ AC-182/AC-184/AC-188；文件范围：允许 `core/providers/asr/sherpa_streaming.py`（新增）、禁改其它 provider；验证命令：`pytest tests/test_sherpa_streaming.py -q`（T75 转绿）
  - 依赖：T75
- [x] T77 [P] 判停仲裁改造单测（在既有 `tests/test_turn_taking.py` 追加、先红）：把 `_evaluate` 的「增量识别整段重跑 + stable_prefix_lock」改为「读 ASR provider 当前输出文本 → EOU predict」的可注入替身（StubASRText 提供 `current_text()`）；覆盖 AC-89/90/91/92/94 既有语义零回归 + AC-183（判停文本=当刻最新累计文本、与 EOU 同源）+ AC-185（撤回窗内有声帧撤销判定、续喂不重置 state）+ AC-187（裁决链路不依赖 `incremental_asr`）；替身不加载权重/不联网/不占端口。验收点 ↔ AC-89/90/91/92/94/183/185/187；文件范围：允许 `tests/test_turn_taking.py`（追加）、禁改其它测试；验证命令：`pytest tests/test_turn_taking.py -q`（先红）
  - 依赖：无
- [x] T78 判停仲裁改造实现（`core/handle/turn_taking.py`）：去除 `from core.providers.eou.incremental_asr import ...` 依赖（`EvaluationThrottle`/`decode_opus_frames_to_pcm`/`stable_prefix_lock`/`monotonic_ms` 迁移到本模块或 `core/utils/` 中立工具）；`_evaluate` 改为从连接持有的 ASR 输出文本源（`conn.asr_text_source.current_text()` 或等价注入点）取当刻累计文本、直接喂 `provider.predict`，不再整段重跑识别；`TurnEndDecision.middle_text` 语义改为 ASR 输出文本、`final_text` 提交时回填同一份；撤回窗内有声帧只撤销判定结论、不重置 ASR state；EOU 异常仍降级回退（AC-92）。不变量：决策只挂 conn+日志不进对话、提交去重、provider 无关；验收点 ↔ AC-89/90/91/92/94/183/185/187；文件范围：允许 `core/handle/turn_taking.py`、`core/utils/`（中立工具）、禁改 connection/handle 提交段；验证命令：`pytest tests/test_turn_taking.py -q`（T77 转绿）
  - 依赖：T77
- [x] T79 提交链路直送改造 + 测试：`core/providers/asr/base.py` 的 `receive_audio` 判停提交分支改为「判停通过 → 把 ASR 当刻文本直接走既有 `startToChat` 封装/声纹并发/上报/长度门，跳过 `speech_to_text` 二次识别」；新增复用方法（如 `handle_text_submit(conn, text)`）抽出 `handle_voice_stop` 里 ASR 结果之后的公共段（声纹并发、长度门、enqueue_asr_report、`startToChat`），判停直送与既有识别路径共用。`tests/test_turn_end_eou_it.py` 追加断言：判停文本=送大模型文本、零二次 `speech_to_text` 调用、每帧只喂一次、S2S 不经 EOU（AC-183/184/188）。不变量：既有静音回退路径与手动 listen 零回归、声纹并发保持、协议零变更；验收点 ↔ AC-183/184/188；文件范围：允许 `core/providers/asr/base.py`、`tests/test_turn_end_eou_it.py`；验证命令：`pytest tests/test_turn_end_eou_it.py tests/test_turn_taking.py -q`
  - 依赖：T78, T76
- [x] T80 装配链路改造（`core/websocket_server.py` + `core/connection.py`）：`_initialize_eou` 不再构造 `SenseVoiceIncrementalRecognizer`，改为装配/暴露 ASR 输出文本源供判停读取（本地流式 provider 的 `current_text`；离线/云端流式 provider 以其既有输出接入同一文本源）；`ConnectionHandler` 持有该文本源并在音频帧入口喂帧（本地流式档）、在 ASR 产出文本时回填（离线/云端档）；S2S 激活时跳过判停文本源（DEC-2 排除）。不变量：EOU 加载失败仍回退静音阈值、运行期零联网、S2S 既有链路零改动；验收点 ↔ AC-182/186/188；文件范围：允许 `core/websocket_server.py`、`core/connection.py`；验证命令：`pytest tests/test_turn_end_eou_it.py tests/test_eou_provider.py -q` + 既有 EOU 测试零新增失败
  - 依赖：T76, T78
- [x] T81 删除增量识别组件与残留引用：`core/providers/eou/incremental_asr.py` 删除；全部引用点迁移（`core/providers/asr/base.py` 的 `monotonic_ms`、`core/websocket_server.py`、`core/handle/turn_taking.py`、测试 `test_turn_prefix_lock.py`/`test_turn_end_eou_it.py`/`test_fire_red_asr.py` 的增量识别用例按新链路改写或删除——CHK-3 裁定删除该组件及既有单测）。不变量：其余 provider/EOU 基线零新增失败、grep `incremental_asr` 只剩历史文档留痕、零 DDL/零 vp-config；验收点 ↔ AC-187；文件范围：允许上述引用文件与测试；验证命令：`grep -rn incremental_asr core/ tests/ --include='*.py'` 计数为 0 + `pytest tests/ -q` 全量零新增失败
  - 依赖：T78, T79, T80
- [x] T82 配置模板更新：`config.yaml` 新增 `ASR.SherpaStreaming` 段（type: sherpa_streaming / model_dir: models/sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30 / output_dir: tmp/ / num_threads: 2；selected_module.ASR 默认不动）+ 判停参数注释同步（CHK-4 可优化、SPEC 不锁死值）；`data/.config.yaml`（运行期不入库）不改由用户验收时裁定。不变量：既有 ASR 配置段零改动、模板 yaml 可解析；验收点 ↔ AC-182 前置、design §3.18 配置落点；文件范围：允许 `xiaozhi-esp32-server/config.yaml`、禁改 `data/.config.yaml`；验证命令：`python -c 'import yaml;yaml.safe_load(open("config.yaml"))'` + pytest 配置模板断言
  - 依赖：无
- [x] T83 IT-27 集成测试落地与回填：`tests/it/test_single_asr_turn_end_it.py` 按 IP-27 八组断言落地（①长句≥2停顿一次提交②停顿窗零提交③判停文本=送大模型文本且零二次识别④每帧只喂一次⑤撤回续喂 state 不重置⑥EOU/空文本失败路径⑦无 incremental_asr 且决策含来源标识⑧本地离线/云端流式同链路+原 provider 在位+S2S 不经 EOU），测试类名回填 `integration-test.md` IP-27/IT-27（状态 `待回填` → 实测结论）；替身装配同构（真实判停仲裁器+startToChat 缝、替身 ASR/EOU），不占 8000/8003/8013。验收点 ↔ IT-27 全部断言、AC-89/90/92/94/182~188；文件范围：允许 `xiaozhi-esp32-server/tests/it/` 新增、`specs/specs/xiaozhi-service/specify/integration-test.md` 回填段；验证命令：`cd xiaozhi-esp32-server && python -m pytest tests/it/test_single_asr_turn_end_it.py -q && python -m pytest tests/ -q`（全量零新增失败）
  - 依赖：T79, T80, T81
- [ ] T84 运行配置切换与冒烟（合并后主干执行）：主工作区 `data/.config.yaml` 按用户裁定切 `selected_module.ASR: SherpaStreaming`（流式本地）+ 模型权重就位（离线分发到 `models/sherpa-onnx-streaming-zipformer-zh-xlarge-int8-2025-06-30/`，二进制不入库）+ 判停参数按实测优化；启动冒烟验证识别链路可用、逐帧喂入日志与判停决策日志（U-1 留证）。不变量：回退路径（改回 FireRedASR/SherpaASR/SherpaStreaming）均为纯配置操作、不动其它运行配置；验收点 ↔ AC-182 运行态 + U-1 留证；文件范围：仅 `data/.config.yaml`（gitignore）与 `models/`（不入库）；验证命令：主工作区启动日志无装配错误 + 逐帧识别/判停/直送日志产出
  - 依赖：交付闸门合并主干后
- 可并行组：{T75, T77, T82}（测试文件/配置不重叠）；依赖顺序：T75→T76、T77→T78、{T76,T78}→T79/T80→T81→T83→（合并后）T84；T82 独立

## 20261129_nonstream-eou-fallback 非流式 ASR 退化停顿阈值上传（纠偏回流）
本需求目标：非流式 ASR provider（无 `current_text()`，如 qwen3_asr_flash）不误装 EOU 文本判停、不调用不存在的 `recognize()`，退化既有 VAD 静音阈值上传链路；流式 provider 链路零变更。
本需求独立验证：`pytest tests/test_nonstream_eou_fallback.py tests/test_turn_taking.py tests/test_single_asr_turn_end_it.py -q` 全绿 + 全量 pytest 相对合并后主干零新增失败。
- [x] T85 [P] 非流式退化先红单测（AC-189/IT-27 断言⑨）：新增 `tests/test_nonstream_eou_fallback.py`——① 无 `current_text()` 的 ASR 替身经连接装配后 `turn_taking is None`、日志标「非流式退化静音阈值」② 该替身的 `recognize`/`current_text` 零调用（用 `__getattr__` 计数或显式无这些方法）③ 上行音频帧走既有 VAD 静音阈值 → `handle_voice_stop` → `speech_to_text` → `startToChat` 提交一次 ④ 具备 `current_text()` 的替身仍装配仲裁器并走 EOU 直送（回归 AC-182）。替身不加载模型/不联网/不占 8000/8003/8013。不变量：流式档零回归、既有旁路零回归；验收点 ↔ AC-182、AC-189、IP-27/IT-27 断言⑨；文件范围：允许 `xiaozhi-esp32-server/tests/test_nonstream_eou_fallback.py` 新增、禁改其它测试；验证命令：`cd xiaozhi-esp32-server && python -m pytest tests/test_nonstream_eou_fallback.py -q`（先红：装配门禁未加时 ① 失败）
  - 依赖：无
- [x] T86 装配门禁 + 删兼容分支实现（AC-189）：`core/connection.py` 的 EOU 装配段以 `hasattr(asr, "current_text")` 为门禁——缺则不装配 `TurnTakingArbiter` 并打一条 INFO（非流式退化、静音阈值接管），有则照旧装配；`core/handle/turn_taking.py::_evaluate` 删除 `recognize([])` else 兼容分支、只走 `self.recognizer.current_text()` 单通道（头部注释同步 20261129 纠偏口径）。不变量：流式 provider 装配与直送零变更、`speech_to_text`/`startToChat` 签名零变更、EOU 异常降级路径零变更、零 DDL/零 vp-config；验收点 ↔ AC-182、AC-189、design §3.18 文本源判据；文件范围：允许 `xiaozhi-esp32-server/core/connection.py`、`xiaozhi-esp32-server/core/handle/turn_taking.py`；验证命令：`pytest tests/test_nonstream_eou_fallback.py tests/test_turn_taking.py -q`（T85 转绿）
  - 依赖：T85
- [x] T87 全量回归与交付证据（AC-189/C-完工检查）：跑核心链路 4 文件 + 全量 pytest，与合并后主干 `7c8dbcd6` 基线同组对比失败集合，确认零新增失败；证据快照落 `specs/specs/xiaozhi-service/review/20261129_nonstream-eou-fallback-delivery.md`（任务→AC→证据对账 + 基线对比）；`integration-test.md` 断言⑨测试类状态回填。不变量：不靠放宽断言制造通过、不删既有测试；验收点 ↔ AC-189、IT-27 断言⑨；文件范围：允许 `specs/specs/xiaozhi-service/review/` 新增、`specify/integration-test.md` 回填；验证命令：`pytest tests/test_nonstream_eou_fallback.py tests/test_sherpa_streaming.py tests/test_turn_taking.py tests/test_single_asr_turn_end_it.py -q` + 全量 `pytest tests/ -q`
  - 依赖：T86

- 可并行组：无（T85→T86→T87 串行：同一链路先红→实现→回归）；依赖顺序：T85 → T86 → T87

> 〔2026-11-29 交付归档：20261129_wake-response-policy 分节任务全部完成，按 ③ IMPLEMENT 阶段 C 口径清除；任务历史查 git（T88~T91，实现提交 `3d252c87`），任务→AC→证据快照见 `specs/specs/xiaozhi-service/review/20261129_wake-response-policy-delivery.md`。〕

## 20261130_offline-wake-prompt 离线唤起提示与 10s 后回钟表
本需求目标：服务器未连接时唤起小智，本地播报「网络不可用，请稍后再试」→ 播报结束起算 10s → 复用 `kXiaozhiIdleTimeout` 回钟表
本需求独立验证：QEMU 断服务唤起 → 捕获本地 Opus 播报输出非空 → 10s 后当前应用为 `ClockApp`；host 纯逻辑单测全绿 + 全量回归零新增失败

- [x] T92 [P] 构建期生成 Opus 裸帧资源（音频资产）
  - 输入: `/tmp/tts_probe.mp3`（edge-tts 7.4.1 离线预生成「网络不可用，请稍后再试」2.88s）、`design.md` §3.20 DEC-9 终稿（Opus 16kbps/60ms 裸帧约 4.6KB）、embedded2 AGENTS「声明实现分离/`.h` 入 include」
  - 输出: `xiaozhi-esp32/scripts/make_clock_assets/` 下新增提示音生成脚本（mp3→ffmpeg 转 Opus→剥 ogg 提裸帧→bin2c C 数组）+ 固件侧 `main/xiaozhi/include/network_unavailable_prompt.h`（资源声明：裸帧字节数组、总字节数、帧数、帧长 60ms、采样率 16000）与 `main/xiaozhi/network_unavailable_prompt.cc`（生成的 `const uint8_t` 常量数组，约 4.6KB）
  - 不变量: 构建期一次性动作、设备运行时零联网/零解码器依赖；裸帧可被 `esp_opus_dec_decode(self_delimited=false, frame_duration=60ms)` 逐帧解码；资源不写入运行库；注释中文
  - 验收点: ↔ AC-196（资源内容对应文案、体积 ≤8KB）、design §3.20 音频资产；脚本 `bash -n` 通过、生成物字节数静态断言 ≤8192
  - 文件范围: 允许 `xiaozhi-esp32-scripts/make_clock_assets/` 新增脚本、`xiaozhi-esp32-embedded2/main/xiaozhi/include/network_unavailable_prompt.h`、`xiaozhi-esp32-embedded2/main/xiaozhi/network_unavailable_prompt.cc`；禁止改既有 `clock_default_theme.*`、禁止改 `main/xiaozhi/xiaozhi_app.*`
  - 验证命令: `bash -n <新脚本>` + 生成物字节数 `wc -c` ≤8192 + 裸帧数/帧长对账
  - 依赖: 无

- [x] T93 [P] 先写 host 纯逻辑测试（先红）：AC-196 资源体积/裸帧元数据 + AC-197 定时器装载口径 + AC-199 互斥门控
  - 输入: T92 资源声明头、AC-196~200 判定句、`test/xiaozhi/CMakeLists.txt` 约定（host 用 `add_executable`+unity+`add_test`）、embedded2 AGENTS「可测性设计优先、能 host 就不 QEMU」「日志存在≠行为发生」
  - 输出: `test/xiaozhi/test_offline_prompt_gate.cc` —— 抽零依赖纯逻辑门控（如 `offline_prompt_gate.h`）：① 资源体积 ≤8KB + 帧数×60ms≈2.88s ② 10s 定时器仅由播报结束回调装载、播报中未装载、超时值恒 10000ms（不随 voice_timeout 变）③ 播报/TTS 互斥（同一时刻占用标志唯一）④ 失败降级仍装载定时器；测试名带 AC 号
  - 不变量: 纯逻辑零 ESP 依赖（host 可编译）、不桩掉被测产物、断言到值层（超时期望 10000、体积上限 8192、互斥标志布尔真值），不靠日志命中兑 AC
  - 验收点: ↔ AC-196、AC-197、AC-199；先红确认（新测试因门控未实现而失败）
  - 文件范围: 允许 `xiaozhi-esp32-embedded2/test/xiaozhi/test_offline_prompt_gate.cc`、`xiaozhi-esp32-embedded2/main/xiaozhi/include/offline_prompt_gate.h`（纯逻辑定义）、`test/xiaozhi/CMakeLists.txt` 追加 add_test；禁止改 `xiaozhi_app.*`
  - 验证命令: `cd xiaozhi-esp32-embedded2 && ./test/run_all_host_tests.sh xiaozhi`（本轮新测试先确认失败）
  - 依赖: T92

- [x] T94 实现本地 Opus 播报 helper（独立解码器 + 充裕栈播放任务）
  - 输入: T92 资源、T93 门控契约、`design.md` §3.20 播放互斥段、embedded2 AGENTS「大栈放 PSRAM、返回必须检查、WithCaps 删除纪律、PSRAM 栈禁读 flash」、`xiaozhi_app.cc:1487-1518` 既有解码器与 `:1521-1523` 栈溢出教训、`sleep_audio.cc` 静态栈范式
  - 输出: `XiaozhiApp` 新增本地播报方法：独立 `esp_opus_decoder` 实例（Open/Close 随播报生命周期）、独立充裕栈播放任务（`TaskDomain::kPsramOnly`，任务内只做纯内存解码+DeliverPcm、不读 flash）、逐帧 `esp_opus_dec_decode()` 解成 16kHz PCM → `EnsureCodec()`+`StartOutput()`（幂等）+`DeliverPcm()` → 播完 `StopOutput()` 并关解码器；`PlayPrompt(kNetworkUnavailable)` 走此路径，其余 PromptId 零改动
  - 不变量: 解码任务与会话 `AudioOutputTask` 不共用解码器/播放队列；与服务端 TTS 播报互斥（同一时刻 codec 只归一路）；任务创建/堆分配失败须有可观测降级（日志+表情）不得静默；不写 NVS/Flash 于 PSRAM 栈；中文注释
  - 验收点: ↔ AC-196、AC-199、design §3.20 播放链路
  - 文件范围: 允许 `xiaozhi-esp32-embedded2/main/xiaozhi/xiaozhi_app.cc`、`main/xiaozhi/include/xiaozhi_app.h`；禁止改 `test/`（测试在 T93 已写）、禁止改 state/app_manager/clock
  - 验证命令: `idf.py build`（QEMU 板）EXIT=0 + host 全量 `./test/run_all_host_tests.sh xiaozhi`
  - 依赖: T93

- [x] T95 实现离线分支播报结束装 10s 定时器 + 到点回钟表
  - 输入: T93/T94 门控与播报 helper、`design.md` §3.20 计时段、`xiaozhi_app.cc:918-928` 离线分支现状、`app_state_machine.cc:137-142` 既有 `kXiaozhiIdleTimeout→kClock`、embedded2 AGENTS 状态机/事件总线纪律
  - 输出: `StartChat` 的 `kCloudDown && !OpenSession() && is_wake` 分支：播报完成后调 `offline_prompt_gate` 装载独立 `esp_timer`（10000ms 一次性）；到点 `StopChat()` + 经 `EventBus::Instance().Post(kAppEventBase, kXiaozhiIdleTimeout, ...)`（复用既有迁移）；播报/TTS 到达或用户退出 → 停播 + `esp_timer_stop()` 取消；资源失败降级仍装载定时器
  - 不变量: 不改 `idle_two_stage_gate` 两档计时、不改状态机迁移表、不改协议帧、不改 server/mobile；定时器只在该分支装载、在线分支零影响；重复唤起不重复装载（先 stop 再 start）
  - 验收点: ↔ AC-197、AC-198、AC-199、AC-200、IP-29 断言②③
  - 文件范围: 允许 `xiaozhi-esp32-embedded2/main/xiaozhi/xiaozhi_app.cc`、`main/xiaozhi/include/xiaozhi_app.h`；禁止改 state/app_manager/clock/协议
  - 验证命令: `idf.py build` EXIT=0 + `./test/run_all_host_tests.sh xiaozhi`（T93 测试转绿）
  - 依赖: T94

- [x] T96 集成测试 IT-29（QEMU 离线场景运行级，本环境 SKIPPED(env) 如实记录）
  - 输入: IP-29 五组断言、embedded2 AGENTS「L2 启动链路」「QEMU 端口避开 5555/5557 用 5590-5599」「日志≠行为发生」「AI 自起自清」
  - 输出: `test/boot/run_offline_prompt_e2e.sh`（或纳入既有 `run_boot_test.sh` 分支）：起无服务端 QEMU（空闲 REPL 端口）、REPL 触发 `wake`、断言 codec 输出非空（AC-196）、10s 后 REPL `human`/状态查询显示当前应用 `ClockApp`（AC-198）；失败记 `SKIPPED(env)` 不判 FAIL 的条件须写明；`integration-test.md` IP-29「测试类」回填实际脚本名
  - 不变量: 不占 5555/5557/8000/8003/5597；验证结束自动清理 QEMU 进程与临时镜像；不把日志出现当行为通过、断当前应用必须查状态/呈现
  - 验收点: ↔ IP-29 / IT-29 断言①③、AC-196、AC-198
  - 文件范围: 允许 `xiaozhi-esp32-embedded2/test/boot/run_offline_prompt_e2e.sh` 新增、`specify/integration-test.md` IP-29 回填；禁止改其它 boot 脚本
  - 验证命令: `bash test/boot/run_offline_prompt_e2e.sh`（AI 自起自清）+ `bash -n` 语法
  - 依赖: T95

- [x] T97 全量回归 + 交付证据快照（阶段 C 前置）
  - 输入: T92~T96 全部产出、AC-196~200 全集、IP-29 回填状态
  - 输出: 全量 host（`test/run_all_host_tests.sh`）+ `idf.py build` + L2 启动链路（`test/boot/run_boot_test.sh`）+ 全量 pytest（server 侧零改动，对账零新增失败）；证据快照落 `specs/specs/xiaozhi-service/review/20261130_offline-wake-prompt-delivery.md`（任务→AC→证据对账 + 基线对比）；逐 AC `grep` 带号测试方法确认 AC-196~200 全覆盖
  - 不变量: 不靠放宽断言制造通过、不删既有测试、不拿旧报告充数（本次报告须重新生成）
  - 验收点: ↔ AC-196~200 全覆盖、IP-29 矩阵缺口 0、交付闸门
  - 文件范围: 允许 `specs/specs/xiaozhi-service/review/` 新增、`specify/integration-test.md` 回填；禁止改 AC 正文
  - 验证命令: `./test/run_all_host_tests.sh` + `bash test/boot/run_boot_test.sh` + `cd xiaozhi-esp32-server && pytest tests/ -q`（对账基线）
  - 依赖: T96

可并行组：无（T92~T97 串行：资源→测试先红→播报实现→定时器→QEMU 集成→全量回归）；依赖顺序：T92 → T93 → T94 → T95 → T96 → T97
