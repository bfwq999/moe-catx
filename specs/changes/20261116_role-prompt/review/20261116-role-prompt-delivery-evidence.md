# 交付证据快照 — 20261116_role-prompt（角色自定义提示词与机器人称呼）

> 需求：`20261116_role-prompt`（F-22 · AC-122~125 ＋ F-23 · AC-126~130）。本快照随 ③ IMPLEMENT 阶段 C 归档落盘。
> 实施日期：2026-11-16~17 · 需求分支：`xiaozhi-esp32-xiaozhi-service`（worktree `/home/leiyf/esp/xiaozhi-esp32-xiaozhi-service`）
> 落点工程：`xiaozhi-esp32-server`（主体）+ `xiaozhi-esp32-mobile`（AC-128）+ `xiaozhi-esp32-embedded2`（AC-130 切片 B 升格交付）。

## 1. 交付物清单（T-35~T-45）

| 任务 | 内容 | 提交/文件 |
| --- | --- | --- |
| T-35 | 角色目录形态：`data/roles.json` → `data/roles/roles.json` + 8 份预置提示词文档（= 自动生成段逐字等价，CHK-6）；`roles_file.py` 目录读取 + `prompt_file` 校验四分支（非字符串跳过 warn / 缺省空串=未定义 / 穿越绝对路径拒绝 warn / 文档缺失为空=未定义）+ `read_prompt_text`（相对索引目录、每次读盘即时）+ `list_roles` 剥离内部键（AC-125） | 909a51df |
| T-36 | `resolve_device_persona` 两级优先：文档 strip 非空 ⇒ 原文替代自动生成段（persona_note 不融入、字面量注入）；缺失/为空/缺省 ⇒ 自动生成逐字零回归（AC-123） | 909a51df |
| T-37 | DDL：`V20261116233730__add_devices_bot_name.sql`（t_devices.bot_name VARCHAR(32) NULL）+ schema.sql 快照 + models.py 列/to_dict | 3b15dcf6 |
| T-38 | bind 接口称呼扩展：`DeviceService.bind_device` 可选 bot_name（携带 trim≤32 写入 / 空串清空 NULL / 缺省不变；非字符串与超长走既有 400 零新增码）+ 响应/设备列表回显（AC-126） | 00502ead |
| T-39 | 下发双通道：OTA 响应 `bot_name`（已设置携带、未设置/清空/未绑定不携带键）+ **伴随 `bot_name_pinyin`**（T-43 补登记，拼音串口径取证定稿）；bind 即 WS 热更新帧 `{type:bot_name,bot_name,pinyin,session_id}`（帧形态同 send_emote 先例；pypinyin 单一真源 `core/utils/bot_name_pinyin.py`）（AC-127） | 00502ead + T-43 批 |
| T-40 | 会话提示词身份句：`resolve_device_persona` 收口注入「你的名字是『<称呼>』。」固定于角色段之前（无角色设备单独成段；未设置逐字零回归）（AC-129） | 00502ead |
| T-41 | server 测试：IT-16 断言⑧⑨ 全落地 + 单测全绿 + `integration-test.md` IP-16 测试类回填 | 00502ead + 本批 |
| T-42 | mobile 称呼表单：注册屏可选输入（零填不发送）+ api 第 4 参 + 详情屏回显 + i18n 键集旁路登记；moecat-device spec AC-2 口径更新（三控件）+ 变更记录 | 85e7a7ac |
| T-43 | embedded2 设备端：`EspMultiNet`（wake_word 组件，与 EspWakeWord 同构双路径模型加载/命令词运行时加载重载/命中回调）+ 框架 `WakeDevice::SetWakeCommand` 虚缝（默认空操作）+ 两板 wake 实现（Init 双模型独立降级 / Start/Stop 联动 / RunCapture 双喂 / 命中 EmitWakeWord("bot_name") 走既有唤醒链路）+ OTA `bot_name_pinyin` 解析装载 + WS `bot_name` 帧订阅装载/清除 | 本批 |
| T-44 | IT-18 落地：host 档 `test/bot_name/test_bot_name_gate.cc`（3 用例）+ 静态 grep 四组 + 三板构建回归 + host 全量 + QEMU 启动链路；`integration-test.md` IP-18 测试类回填（真实 detect 降级桩断言如实登记） | 本批 |
| T-45 | 收尾：三工程全量回归 + 基线对账 + 本快照与归档 | 本批 |

## 2. 任务 → AC → 证据映射

| AC | 判定对象 | 证据 |
| --- | --- | --- |
| AC-122 prompt_file 校验四分支 | pytest | `tests/test_role_prompt_file.py::TestPromptFileValidation_AC122`（5 例，测试名带 AC 号） |
| AC-123 两级优先对拍 | pytest | `TestTwoLevelPriority_AC123`（4 例：文档非空==原文 strip 且自动生成要素/persona_note 不出现；缺失/为空/缺省 == build_persona_prompt 逐字）+ 预置 8 文档等价对拍 |
| AC-124 运行时动态生效 | pytest | `TestRuntimeDynamic_AC124`（2 例：改文档/改索引二次解析即时取新值） |
| AC-125 接口契约零变化 | pytest | `test_AC_125_list_payload_strips_prompt_file`（清单载荷键集不含 prompt_file、字段集不变） |
| AC-126 bind 称呼扩展 | pytest | `tests/test_device_bind_bot_name.py::TestBindBotName_AC126`（4 例：携带落库回显/force 三态/校验拒绝/trim） |
| AC-127 下发双通道 | pytest | `TestWsHotUpdateFrame_AC127`（4 例：帧形态+`pinyin=="xiao qi"`+session_id+旁路零推/缺省零推/清空帧/失败零推）+ `tests/test_bot_name_ota.py`（4 例：携带+伴随 pinyin=`dou dou`/未设无键/未绑无键/既有键零变更） |
| AC-128 mobile 表单 | jest | `DeviceApi.test.ts` +3 例（携带 trim/零填不发键/回显形态）+ `DeviceRegister.test.tsx` AC-2 三控件 + AC-128 编排 3 例 |
| AC-129 身份句 | pytest | `TestIdentitySentence_AC129`（4 例：前置角色段/无角色单独成段/未设置逐字零回归/description 共存） |
| AC-130 设备端 MultiNet | host+静态+构建 | `test/bot_name/test_bot_name_gate.cc`（host 判定层 3 用例）+ 静态 grep 四组（OTA `bot_name_pinyin` 解析 / WS `bot_name` 订阅 / `SetWakeCommand` 缝贯通 / 双喂点）+ 三板 `idf.py build` EXIT=0（waveshare/moe 编译 esp-sr MultiNet；qemu 板零影响）；QEMU 启动链路档 SKIPPED(env)（gen 镜像既有几何校验失败留证，见 §4#7） |

## 3. AC 覆盖做差（spec.md F-22/F-23 全量 AC-122~130）

- AC-122~125（F-22）：**全覆盖**（pytest 带号可 grep）；AC-125 兼 grep 断言（清单键集）。
- AC-126~129（F-23 切片 A）：**全覆盖**（pytest 带号可 grep）。
- AC-130（F-23 切片 B）：**覆盖（真机 detect 效果待 ⑤）**——host 判定层 + 静态 grep + 三板构建 + QEMU 零回归承载；真实 MultiNet detect（mn6_cn 资产烧录 + 命中唤醒）按 IP-18 装配同构声明**降级为桩断言并如实登记**（资产需烧录侧放 `/assets/multinet`，同 wake_word 模型机制），真机效果归 ⑤。

缺口四分类：**missing 0 / partial 0 / contradicts 0 / unrequested 0**；waived：AC-130 真机 detect 档（升级条件：烧录 mn6_cn 资产）。

## 4. 验证命令与结果（本次实跑）

| # | 命令 | 结果 |
| --- | --- | --- |
| 1 | server 相关 12 套件（角色/bind/OTA/迁移等） | **105 passed**（含新增 test_role_prompt_file 16 例 / test_device_bind_bot_name 11 例 / test_bot_name_ota 4 例） |
| 2 | server 全量 `pytest tests -q --ignore=test_clock_package_import` | **811 passed / 12 failed ≡ master 基线同集**（music e2e×4 / ai_settings×1 / db_migration×1 / tts_stream×6，stash 对账留证）；零新增失败 |
| 3 | mobile `pnpm test` | **671 passed / 5 failed ≡ master 同集**（header-shell / OfflineForm / MoeCatHeaderIT 既有失败留证）；device 套件 54 passed |
| 4 | mobile `tsc --noEmit` / `pnpm lint` | 与 master 基线同（DeviceStore.test 既有 6 条 status 缺失类型告警 / lint error 9=9），**零新增** |
| 5 | embedded2 `./test/run_all_host_tests.sh` | **23 模块 21 通过**（bot_name 新增 PASS；clock / digital_human 为既有环境性失败，见 F-18 快照 §4） |
| 6 | embedded2 三板 `idf.py build` | **waveshare / moe / qemu 全部 EXIT=0**（多网络源入 AEC 板编译；qemu 板零影响） |
| 7 | embedded2 QEMU L2 `run_boot_test.sh` | **SKIPPED(env)＋既有失败留证**：`./gen_qemu_flash.sh` 几何校验对 qemu 分区表（assets 0x9E0000 @0x800000 > 16MB flash）报越界、无法出镜像——**master 态 stash 对账同样失败**（`GEN_EXIT=1` 同文），属既有工具链/分区表不一致（非本次改动引入、越需求范围不修，留 ④/独立缺陷单处置）；AC-130③ 零回归改由 qemu 板构建 EXIT=0 + host 全量 21/23 + 判定层 host 测试承载 |

## 5. 实现期取证与疑点记录（按最小合理实现落定，待 ④/用户确认）

1. **帧形态定稿**：WS 下行帧 `{"type":"bot_name","bot_name":<称呼或空串>,"pinyin":<拼音串或空串>,"session_id":...}`（同 send_emote 平铺先例）；OTA 兜底键 `bot_name` + 伴随 `bot_name_pinyin`（server-api §1.3 已补登记）。设备侧未知 type 容错 = 通道按 type 订阅（无订阅者即忽略），旧固件零影响。
2. **拼音串口径**：服务端 pypinyin（0.50.0，requirements.txt 显式登记；esp 环境已装）小写空格分隔，单一真源 `core/utils/bot_name_pinyin.py`（OTA 与 WS 帧共用）。
3. **bind 同账号无改名路径**：bind 对同账号占用维持既有 CHK-1 拒绝口径 ⇒ 称呼仅在（重）绑定时设定（与用户原话「在绑定设备时增加称呼」一致）；同账号在线改名如需支持另立需求。
4. **MultiNet 模型资产**：mn6_cn（esp-sr 组件自带，约 3.6MB）需烧录侧放入 `/assets/multinet`（同 wake_word 模型机制）；无资产 ⇒ 称呼唤醒不可用（warn 降级不崩、零回归）。真机命中效果归 ⑤。
5. **多轮命中语义**：MultiNet 命中一轮后停检防重复命中；`StartDetection` 重启即自动重装（与 WakeNet 重启语义对齐）；WS 热更新帧随到随重载。
6. **ota_handler.py 行尾规范化**：该文件在基线（31138b8c）为 CRLF 行尾（全文件），经本轮 python 编辑统一为 LF——合并提交中呈 999 行整文件重写痕（517+/482-），语义零变更（两侧逐行仅行尾差异，LF 版全量测试通过）；后续 blame 以本轮为界。其余 server 改动文件基线均为 LF、diff 即实际改动量。
7. **QEMU 镜像生成既有缺陷（越范围不修，留 ④/缺陷单）**：`gen_qemu_flash.sh` 几何校验与 qemu 板分区表不一致（assets 0x9E0000 @0x800000 > 16MB flash，分区表注释自称「总占用仍为 16MB」与实际几何矛盾）——master 态同样失败、无法出镜像跑 L2 启动链路；本轮 AC-130③ 零回归改由 qemu 板构建 EXIT=0 + host 判定层承载。

## 6. ⑤ 人工验收清单（真机/真环境）

1. 烧录含 mn6_cn 资产的固件（assets 分区放置 MultiNet 模型）后，设置称呼 → 启动日志含「称呼命令词已装载: <拼音>」；念称呼可唤醒小智（等价唤醒词命中）；「你好小智」仍并存可用。
2. 在线改称呼（bind 重发）→ 设备日志「称呼热更新装载」，无需重启即按新称呼唤醒；清空称呼 → 命令词停用、仅默认唤醒词生效。
3. 服务端未设称呼的设备：OTA 响应无 bot_name/bot_name_pinyin 键、WS 零推送、提示词渲染与升级前逐字一致（零回归）。
4. 角色提示词：改角色文档（`data/roles/<角色名>.md`）→ 新建会话人设即时取新值；文档为空/删除 → 回退自动生成人设。
5. 移动端注册屏称呼输入：零填不发送（抓包 bind 请求体无 bot_name 键）、填写随提交、详情屏回显。
