# quickstart.md — voiceprint 端到端验证指南（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `./integration-test.md` 的跨单元集成测试设计；保留的 `TP-n`/`UT-n` 为原编号，映射见该文件文末「旧 TP/UT → 新落点映射」表。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（integration-test.md 只留指针，不复制命令）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）的 WSL Ubuntu 内执行；Python 环境为 server 子工程依赖（推荐 3.10，`torch/torchaudio==2.2.2` 锁定，`speakerlab` 需 `pip install git+https://github.com/modelscope/3D-Speaker.git`）。
>
> **本迁移轮（2026-10-20）执行纪律**：按并行任务硬约束**未执行任何 pytest/构建/连库/服务启动命令**——§1 单测命令为「历史已跑 + 待复跑」登记（历史证据 2026-09-04 三轮 9/13/14 passed），§2~§4 静态断言本轮以只读 grep 复核，§5 运行级从未留证、标环境前提不伪造。

## 1. 单元测试（AC-1~2/4/6/7/10~12 / TP-1/2/4/5/7/8/9/10；历史 PASS，本轮未复跑）

```bash
cd xiaozhi-esp32-server && python -m pytest tests/test_voiceprint_local_priority.py tests/test_voiceprint_auto_enroll.py -v
# 期望：14 passed（2026-09-04 R3 基线）；两用例文件含 AC-1/2/4（monkeypatch 假 snapshot_download 计次归零、
# FileNotFoundError 消息含 campplus_cn_common.bin 与「未启用联网下载」）、AC-6/10/11/12（登记/roster 重载/
# 频率持久化/Top-5 裁剪/预配置保护/embedding 复用计次、conn 无暂存属性断言）
```

- 环境前提：torch/torchaudio、modelscope 可导入（单测不联网、不加载真权重——假权重 tmp_path）；无 CUDA 亦可（CPU 分支）。

## 2. 加载策略静态断言（AC-1~4 / TP-1/2/8）

```bash
cd xiaozhi-esp32-server/core/utils
grep -nE 'os\.path\.exists\(local_pt\) and os\.path\.getsize\(local_pt\) > 0' voiceprint_provider.py   # 本地优先判定（存在且非空）
grep -nE 'raise FileNotFoundError|未启用联网下载|获取方式' voiceprint_provider.py                        # 缺失即清晰报错（含路径与指引）
grep -cnE 'snapshot_download\(' voiceprint_provider.py                                                 # 期望：仅错误文案字符串内出现，无调用点（计数=0 个真实调用，审查命中行）
grep -nE '本地声纹模型已加载\(本地优先\)' voiceprint_provider.py                                        # AC-3 日志文案锚点
```

- 判定口径：`snapshot_download` 须只作为**指引文案**出现（f-string 内），任何 `= snapshot_download(...)`/`from ... import snapshot_download` 执行语句出现即 FAIL。

## 3. 自动登记链路静态断言（AC-5/7/9/10/12 / TP-3/5/6/7）

```bash
cd xiaozhi-esp32-server
# 注入与剔除（connection.chat，function_call ∧ depth==0 ∧ 未知标记 ∧ 开关）：
grep -nE '_speaker_unknown|REPORT_SPEAKER_IDENTITY_TOOL|report_speaker_identity' core/connection.py
grep -nE 'direct_answer.*report_speaker_identity|!= "report_speaker_identity"' core/connection.py      # 剔除出业务工具链（real_tool_calls 过滤）
# 标记与不暂存（asr 基类）：
grep -nE '_pending_auto_enroll_wav' core/providers/asr/base.py core/connection.py                      # 须为空（仅测试断言其不存在）
grep -nE '_speaker_unknown = ' core/providers/asr/base.py                                              # 已知⇒False / 未知且有音频⇒True
# 零额外调用回归（AC-7）：
grep -rInE 'judge_self_introduction|_maybe_auto_enroll|min_interval' core/                            # 须为空（首版独立判定/冷却残留清零）
# 特征复用（AC-12）：
grep -nE '_last_embedding|_last_audio' core/utils/voiceprint_provider.py                               # 识别置缓存；enroll_speaker 无显式音频先取 _last_embedding
```

- 控制流类判据（注入即复位、异常仅日志、不进 func_handler）以代码审查双锚：`core/connection.py` chat 注入段与工具收尾段、`core/utils/voiceprint_auto_enroll.py` 回调 try/except。

## 4. 设备隔离与管理面静态断言（AC-8/11/13/14 / TP-10/11/12）

```bash
cd xiaozhi-esp32-server
grep -nE 'per_client_isolation|_safe_client_id|_dynamic_roster_path|_freq_path' core/utils/voiceprint_provider.py   # 隔离目录/三账本路径派生（F-3/F-5）
grep -nE 'register_voiceprint_provider|unregister_voiceprint_provider' core/connection.py                            # 连接建立注册 / 关闭注销（F-6）
grep -nE '/xiaozhi/voiceprint/(enroll|delete|list|\{speaker_id\})' core/http_server.py                               # 路由四形 + OPTIONS
grep -nE 'device-id|client-id' core/api/voiceprint_handler.py                                                        # 请求头定位（device-id 优先）
grep -nE '请使用 local 模式|NotImplementedError' core/api/voiceprint_handler.py                                      # HTTP 模式明确提示
```

## 5. 运行级验证（条件项 · 本轮与历史均未完整执行；执行前须满足全部前提）

**前提**：本地权重已就位（`models/voiceprint/speech_campplus_sv_zh-cn_16k-common/campplus_cn_common.bin` 存在且非空，现状已满足）；`data/.config.yaml` voiceprint 段为 local 模式；ffmpeg 系统依赖与 speakerlab 可导入；启动服务 `python app.py`（**须人工批准启动**——占 8000 端口与外呼 LLM，AI 侧默认不执行）；设备或 xiaozhi-esp32-scripts 模拟器连接。

```text
期望日志序列（UT-14/TP-R2）：
  本地声纹库已按客户端隔离: client=<safe_id> -> data/voiceprint/enroll/<safe_id>
  本地声纹模型已加载(本地优先): models/voiceprint/.../campplus_cn_common.bin (cpu|cuda)
  （说「我是张三」一轮）自动声纹登记成功: 用户亮明身份=张三
  ——全程无第二条独立 LLM 请求日志；data/voiceprint/ 落 _freq/_speakers 账本文件
UT-16（管理端点实调，服务已起时）：
  curl -H "device-id: <连接设备id>" http://<host>:8000/xiaozhi/voiceprint/list
  curl -X POST -F speaker_id=test1 -F @sample.wav -H "device-id: <id>" .../xiaozhi/voiceprint/enroll
```

- 不可达判定：环境不满足（服务未起/权重缺失/speakerlab 未装）时记 `SKIPPED(env)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**。本组件运行级从未留证（旧 loop-state AC-3 即记 PASS(部分)）。

## 6. 已知环境偏差

- 单测导入链需 `modelscope` 包存在（测试以 sys.modules 假替避免真联网）；缺包时 collection 即失败——属环境缺失记 SKIPPED。
- 运行配置真源是 `data/.config.yaml`（`config.yaml` 为模板）；远程配置模式（manager-api 下发）下 voiceprint 段是否随发依部署形态，验证前先确认本地配置生效。

## 变更记录

- 20261020_voiceprint 迁移新建：命令自旧 `design.md` 三节「验证手段」与两测试文件判据迁入编号化；符号真源归 plan；运行级如实标未跑。
