# requirement.md — 20261118_wakenet-switch 原始需求台账

## 1. 需求元信息

- 需求 ID：20261118_wakenet-switch
- 创建时间：2026-11-18（2026-11-19 用户批量拍板并授权直接进入实现）
- 状态：进行中（SPEC 落盘 → ③ IMPLEMENT）
- 主组件（分支归属）：wake（需求分支 `xiaozhi-esp32-wake`，worktree `/home/leiyf/esp/xiaozhi-esp32-wake`，命名按宿主工程 AGENTS.md 需求 worktree 分支命名规范）
- 受影响聚合根：wake（主）+ xiaozhi-service + moecat-device + qemu（联动废止）
- 拍板留痕：2026-11-19 用户指令「确认，check list按推荐，然后直接进入实现，不要再确认check list了」——①卡点1 落盘清单批准；②全部 CHK/DEC 按 AI 推荐采答案（批量拍板，答复即本文件 §4 裁定留痕）；③7a/7c 二次确认显式豁免，SPEC 冻结后径进 ③ IMPLEMENT。

## 2. 原始需求原文（逐轮，不拆分）

- 轮 1（2026-11-18）：「去掉mult net唤醒，改成使用esp 中wakenet，在服务端将输入机器名改成下来选wake net内置的那些中的唤醒词」
- 轮 2（2026-11-18）：「固件端不放精选词，只放一个默认的，支持热更新，服务端固化wake模型清单，绑定设备词原则唤醒词，然后下发对应的模型」
- 轮 3（2026-11-19）：「确认，check list按推荐，然后直接进入实现，不要再确认check list了」

## 3. 业务影响面

- 固件（xiaozhi-esp32-embedded2）：移除 esp-sr MultiNet 称呼命令词链路（EspMultiNet、mn6_cn/fst assets、SetWakeCommand、bot_name 装载路径全删）；WakeNet 唤醒词模型支持运行时热更新——OTA/WS 下发所选词，本地无模型则从服务端下载（manifest+文件+sha256 校验）后热装载切换；assets 仅出厂预置默认词「你好小智」（wn9l_nihaoxiaozhi_tts3）。
- 服务端（xiaozhi-esp32-server）：固化 WakeNet 模型清单（词文本↔模型名↔模型文件随仓库携带）；新增清单查询与模型文件分发（manifest/下载）接口；bind/update 由 bot_name 自由文本改 wake_word 枚举校验；OTA 响应与 WS 热更新帧改 wake_word 载荷；bot_name/pinyin 全链废弃；t_devices DDL 迁移。
- 移动端（xiaozhi-esp32-mobile）：注册/编辑表单「机器人称呼」输入框改「唤醒词」下拉选择（数据源=服务端清单接口，端上零硬编码词表）；详情屏展示所选唤醒词文本。

## 4. 未知项与假设（U-n）与裁定留痕（CHK/DEC 按推荐批量拍板，2026-11-19）

- U-1「热更新」语义 → 裁定（用户轮 2）：在线设备运行时装载切换，无需重启/重烧固件；模型文件从服务端下载。
- U-2 模型文件来源与宿主 → DEC-1（推荐）：esp-sr 2.4.7 内置模型随服务端仓库携带（`models/wake_word/<model>/`），清单固化于服务端模块常量（`core/wake_words.py`）。
- U-3 选取入口 → 裁定（用户轮 2）：绑定注册与编辑设备两处下拉选择；默认预选你好小智。
- U-4 下发协议 → DEC-2（推荐）：OTA 响应恒携带 `wake_word`（未设置=默认模型名）+`wake_word_text`+`wake_model_url`（按请求绝对地址生成）；WS 热更新帧 `{"type":"wake_word","wake_word":...,"text":...}`（下载根复用设备侧 OTA 已存值，帧不带 URL）。
- U-5 词集清单 → DEC-6（推荐）：默认你好小智 + 嗨乐鑫 / Hi ESP / 小爱同学 / 你好小鑫 / 嗨喵喵 / 你好喵伴 / 你好东东 / 小明同学 共 9 项（中文口语词，wn9/wn9l 档单模型 ≈0.3MB，9 项 ≈2.7MB 可随仓携带）。
- U-6 bot_name 存量数据 → DEC-3（推荐）：不映射（自由文本无法对应内置词），统一回默认词；`bot_name` 列随迁移删除（SQLite ≥3.35 DROP COLUMN，实施前核环境版本）。
- U-7 设备本地持久化 → DEC-5（推荐）：已下载模型留存 littlefs（重启免重下）；目标词不落 NVS——每次 OTA/WS 指令驱动，离线启动用默认词。
- U-8 会话提示词注入 → DEC-4（推荐）：设置非默认唤醒词 ⇒ 注入「你的唤醒词是『<词文本>』，用户会用它呼唤你。」；默认/未设置 ⇒ 渲染零回归。
- U-9 qemu 板 detect 仿真边界（qemu F-CHA-06）→ 如实承继：qemu 板验证装载/切换链路（静态 + UT 锚点），运行级 detect 归真机，升级条件不变。
- 归因：以上均属需求澄清与设计取舍裁定，非规范漏洞、非实现偏差；按 constitution I-4.6 不登记 feedback 候选。
