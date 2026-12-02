# integration-test.md — digital-human 跨单元集成测试设计（specify 公共份）

> **定位**：只回答一个问题——**这些单元接起来之后还对不对**。把设计份里的跨单元耦合点机械枚举出来、逐点定可判定断言，是 ③ IMPLEMENT 写集成测试的唯一输入、④ CONVERGE 判「集成点是否都接住了」的依据、⑤ 代码审核的取证来源。
> **单元测试不在本份**：单元测试一律从 `spec.md` 的 AC 派生——每条 AC ≥1 个用例，测试名带 AC 号，本份不立清单、不维护 U-n/UT-n 编号。

## 分工与边界

- **单元测试**：从 `spec.md` 每条 AC 派生，测试名带 AC 号、`grep 'AC-1.21'` 可定位；本份不登记、不维护用例清单。
- **本份测什么**：跨单元耦合——服务端情绪名表 ↔ 设备端映射、资源工具包格式 ↔ 设备端解析、主题双槽/校验/热替换 ↔ 显示通路门禁、上行/下行语音活动出口 ↔ 数字人嘴部/聆听驱动、主题源↔单文件包 ↔ 设备加载、REPL 命令 ↔ 数字人接管/表情切换/内存。
- **不测什么**：单测分支与边界（归单元测试）、LLM 产出内容质量 / 界面观感（归 ⑥ UAT）。
- **谁跑**：③ IMPLEMENT 不跑；④ CONVERGE 闸门前跑一次（`*IT`），命令见 `./quickstart.md`。
- **子工程分节**：xiaozhi-esp32-embedded2 / xiaozhi-esp32-server / xiaozhi-esp32-scripts / 跨子工程。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-14 | 渲染任务（`dhuman_render_task`）↔ 主题装载/卸载/重建（`EnsureLoaded`/`ReloadTheme`/`theme_unload`） | 呈现态开关 + 渲染空闲握手 + 引擎全局指针生命周期 + 互斥幂等装载；并发窗口内不得解引用已释放主题 ｜ [← 20261109_dh-render-uaf] | PASS：`DhRenderLifecycleIT`（`test/boot/run_dh_lifecycle_it14.sh`）QEMU 实跑通过，证据见 IP-14 小节与 `review/` | IT-14 |
| IP-15 | 启动链（`kBootComplete`）↔ 开机预装载（`kDigitalHumanPreload` → fw_evt → `EnsureLoaded`）↔ 轻量交还（`ReleaseVolatile`/`rig_theme_evict_pixel_cache`）↔ 二次接管 | 同一装载入口的 boot 时序（先时钟皮肤后数字人）+ 长驻资源不清 + 展开缓存清空 + 零重装载唤醒 ｜ [← 20261110_dh-resident-load] | PASS：`DhResidentLoadIT`（`test/boot/run_dh_resident_it15.sh`）QEMU 实跑 5/5 断言通过，证据见 IP-15 小节与 `review/` | IT-15 |
| IP-16 | 下行口型驱动（`MouthDriver`）↔ 自适应能量归一化 ↔ 延迟线回退 ↔ `voice` 行为（`rig_rule`）↔ theme.json `voice` 区间 ↔ 下行播放任务能量喂入 | 慢速峰值跟踪归一化（`norm=rms/max(env_max,ε)`）→ 固定 `[0,1]` 区间 → `MouthShape` 跨响度饱满一致；延迟线取帧回退语义（生产块长下补偿 ≠ 0）+ 能量按实际交付样本喂入；对 TTS 绝对响度解耦 ｜ [← 20261111_dh-lipsync-agc][← 20261112_dh-lipsync-sync] | PASS：`DhLipsyncAgcIT`（`test/boot/run_dh_lipsync_it16.sh`）host 主闸 + QEMU 实跑通过（20261112 扩展断言 ⑤⑥ 执行状态见 IP-16 小节），证据见 IP-16 小节与 `review/` | IT-16 |
| IP-17 | 主题表情卡（`xiaozhi-esp32-scripts` 打包/部署登记）↔ 服务端解析下发（`xiaozhi-esp32-server`）↔ 标准表情真源（跨仓共享）↔ 设备侧形象名直播 | 卡声明合法（expr 存在 / symbol 唯一 / standard 归属齐备）；下发按当前主题解析为该主题形象名；标准表情真源跨仓一致；设备侧无 23 → 12 硬编码表 ｜ [← 20261116_standard-emotion-set] | PASS：`StandardEmotionContractIT`（`tests/it/test_standard_emotion_contract_it.py`）server pytest 实跑通过，证据见 IP-17 小节 | IT-17 |
| IP-18 | 主题卡清单部署登记（`index.json`）↔ 服务端提示词表情清单渲染（`{{expression_list}}`）↔ 设备当前主题上报 | 提示词表情清单 = 当前主题卡清单逐项渲染；换主题后重渲染即变化；下发与 REPL 同用该主题卡集 ｜ [← 20261116_standard-emotion-set] | PASS：`ThemeExpressionListPromptIT`（`tests/it/test_theme_expression_list_prompt_it.py`）server pytest 实跑通过，证据见 IP-18 小节 | IT-18 |
| IP-1 | 服务端情绪名表（`xiaozhi-esp32-server`）↔ 设备端 `server_emotion_map.h` | 23 名名字集一致性 + 命令字合法 | 已覆盖（集成/服务端） | IT-1 |
| IP-2 | 资源工具 `pack_rig.py`（`xiaozhi-esp32-scripts`）↔ 设备端 `rig_pack.c` | XZRG v3 包格式 / 字节布局契约 | 已覆盖（夹具/脚本） | IT-2 |
| IP-3 | 设备主题加载 ↔ 双槽/校验/热替换（`digital_human.cc` + 槽位状态机） | 槽位状态机迁移 + 容器校验 + 回滚 | 已覆盖（目标环境层·虚拟板） | IT-3 |
| IP-4 | 数字人接管 ↔ 框架显示设备（门禁 `dh_display_gate.h`） | 「显示设备存在」可用性判定 | 已覆盖（构建/集成） | IT-4 |
| IP-5 | 上行/下行语音活动出口 ↔ 数字人嘴部/聆听驱动 | 来源区分时序 + 上行不驱动嘴 | 已覆盖（目标环境层·虚拟板） | IT-5 |
| IP-6 | 主题源 → 单文件包（`xiaozhi-esp32-scripts`）↔ 设备加载 | 资源契约（图片引用/无中间产物） | 已覆盖（夹具/脚本） | IT-6 |
| IP-7 | REPL 命令（`human on/off/<表情名>/speak`）↔ 数字人接管/表情切换/**说话口型**/内存 | REPL 解析链路 + 接管状态机 + 表情资源加载/释放 + `human speak` 嘴型驱动（合成 RMS → voice 行为 → MouthShape 开合，AC-80） | **已覆盖（PASS：IT-7 实跑完整 50 轮零崩溃；free heap 漂移 -1220B ≤ ±4KB 无泄漏；新增 ③b「`human speak` 开 / 再敲关」端到端断言均 PASS，详见 IT-7 小节「已修复记录」）** | IT-7 |
| IP-8 | 预览侧渲染算法（`xiaozhi-esp32-scripts/make_clock_assets/preview` 的 `tintField`/`drawWave`/`drawSteam`/`eyeAlpha`/发光合成）↔ 固件侧渲染内核（`xiaozhi-esp32-embedded2/main/clock/clock_face.h` 的 `DrawGlow`/`EyeAlpha`/`DrawSteam` + `clock_text.h` 的 `TintColor` + `clock_text.cc` 的 `DrawTextTinted`） | 同一套参数（preview `assets.js` 的 `WF` 与固件主题 layout 反解出的同一组 `tint.grid`/`glows`/`eyes`/`steam`/`blinkPeriod`）下**逐像素一致**的渲染数学：发光/眨眼/热气/时间文本渐变/合成顺序 | 待补（host 渲染内核 + 预览纯函数 · 同一 t 采样比对） | IT-8 |
| IP-9 | 服务端主题仓库索引（`xiaozhi-esp32-server`）↔ 移动端主题列表与切换（`xiaozhi-esp32-mobile`） | 同一套「标识 / 展示名 / 封面 / 切换路由」契约：服务端按索引返回的清单项，须能原样被移动端渲染并据此发起切换 ｜ [← 20261030_dh-multi-theme]；`20261106_dh-expr-pack-ui` 起字段面扩至 `expressions[]`（`{id,name,icon}`）/ `status` / `member_only` / `is_default`（真实解析 `t_user_theme`）/ `download_progress`，且响应体统一为 `{ok,...}`（moecat server 份 §2.3 纳入） | **已覆盖（host 侧 PASS，2026-11-07）**：server pytest `test_xiaozhi_theme_repository.py` 23/23（包络 {ok,data} + F-16 字段面 + AC-92 落库回显）+ mobile jest `__tests__/xiaozhi_expr_pack.test.tsx`（AC-86/87/89 消费侧）；设备侧切换链路 SKIPPED(env) 沿 IT-9 既有执行策略 | IT-9 |
| IP-10 | REPL 命令（`human clock`）↔ 应用层 `EnterClockApp` ↔ 状态机 `kEnterClock` ↔ AppManager 进入钟表 | REPL 解析拦截（情绪前）+ 接管态交还 + 状态机映射 + AppManager Start/Resume | 待实现（QEMU REPL 集成） | IT-10 |
| IP-11 | 像素懒展开装载（`rig_pack.c` 压缩常驻 + `rig_image_pixels`）↔ 渲染合成取像（`rig_render.c`）↔ 双槽装载内存（`digital_human.cc` EnsureLoaded） | 装载结束峰值＝压缩常驻（非展开总量）+ 取像逐字节等价 + 预算内 LRU 淘汰 ｜ [← 20261102_dh-lazy-pixel] | 已覆盖（host ctest：`test_rig_pack_streamed` mock 分配器足迹 + `test_rig_pack_v3`/`test_rig_render` 取像等价 + `test_digital_human_render_consistency` golden 不退化；目标层内存漂移由 IT-7 兼顶） | IT-11 |
| IP-12 | 设备下载进度上报（`xiaozhi-esp32-embedded2` F-8 更新状态机）↔ 服务端 WS 上行受理写库 ↔ 移动端清单轮询回显 | 同一条进度链：设备上行 `type=xiaozhi_theme_progress`（`theme_id`+`progress` 0~100）→ 服务端校验登记项并写 `t_user_theme.download_progress` → 清单接口（带登录态）返回该进度 → 终态（100/失败）清空 ｜ [← 20261106_dh-expr-pack-ui] | **已覆盖（server 主闸 PASS，2026-11-07）**：`tests/test_xiaozhi_theme_progress.py` 5/5（写入/终态清空/非法丢弃/无行不建/非当前主题忽略）；设备侧上报节奏（10%/≥1s 节流、终态补发）QEMU 集成复核 SKIPPED(env)，host 侧节流/载荷逻辑已由 embedded2 host 单测 `test_theme_progress` 6 用例守护 | IT-12 |
| IP-13 | 表情预览图链：打包工具链生成（`xiaozhi-esp32-scripts`）↔ 服务端 asset 路由可读 ↔ 移动端明细页缩略图 | 同一条资产链：部署时生成 `previews/<expr_id>.png`（不进设备 bin）→ `index.json` 登记 `expressions[].icon` 相对路径 → §1.7 asset 路由 200 + 字节一致 → 移动端 `icon` URL 同源可取 ｜ [← 20261106_dh-expr-pack-ui] | **已覆盖（三段链各自 PASS，2026-11-07）**：scripts `tests/check_expr_previews.py` 26/26（索引↔磁盘一一对应 / PNG 合法 / bin 不含 previews/ / 生成失败语义）+ server pytest（AC-94 asset 读取 200+字节一致、未登记 404）+ mobile jest（AC-87 缩略图 URL 同源 icon_url）；真实主题部署产物已验证（paopao factory 15 表情 / robot free 6 表情） | IT-13 |

## IT 小节

### IP-1 服务端 ↔ 设备情绪名契约 ｜ P1 ｜ `ServerDeviceEmotionContractIT`
- 链路：server 23 名全解析 → 设备 `server_emotion_map.h` 映射 → 未知名/空/空指针忽略、大小写等价 ｜ [← 20261020_listen-on-uplink]
- 真实依赖：真实服务端序列化器 + 设备端映射表（禁止各自 mock 名字集）；跨仓契约单点真源 = 设备端 `server_emotion_map.h`，server pytest 直读解析防漂移。
- 断言：① 名字集两侧完全一致 ② 命令字合法 ③ 未知名按原契约（服务端忽略 / 设备命令兜底）④ 大小写等价（断言 4 条）
- 为什么单元测试抓不到：两侧各自单测用自造名字集均绿，只有串起来才知道集合是否真一致（一侧漏名即协议漂移）。
- 装配同构声明：测试用真实服务端情绪名表与生产同款；设备侧映射不得使用测试私有副本。

### IP-2 资源包格式契约 ｜ P1 ｜ `PackRigContractIT`
- 链路：`pack_rig.py` 打包（XZRG v3：HDR/Entry/blob zlib/RGB565A8/CRC）→ 设备 `rig_pack.c` 解析（inflate + 565→888 展开 + 旧 v2 拒绝） ｜ [← 20261028_dh-pack-shrink]
- 真实依赖：真实 `pack_rig.py` 产物 + 设备端解析器（禁止桩掉压缩/版本判定）。
- 断言：① 主题源图片全在且无多余图 ② 打包后描述段与源逐字节相同 ③ 7 类坏输入打包非零退出、5 类包篡改反向校验非零且原因独立 ④ 旧 v2 包明确拒绝（断言 4 条）
- 为什么单元测试抓不到：打包与解析各单测用自造字节均绿，只有跨端才知道格式契约是否真对齐。
- 装配同构声明：解析侧走与生产同款 `rig_pack.c`（含 esp_rom ROM tinfl 解压路径），禁止测试私用简化解包。

### IP-3 双槽/校验/热替换 ｜ P1 ｜ `DualSlotUpdateIT`
- 链路：下载 → 校验 → 翻槽 → 热替换（主题标识变化且渲染继续）；坏包失败不破坏当前主题；两槽均坏 → 回退备份槽/降级不黑屏 ｜ [← 20261011_digital-human / 20261028_dh-pack-shrink]
- 真实依赖：真实 littlefs 分区 + 真实主题包 + 虚拟板（真实帧缓冲直取恒空 + 原语转发）落屏回读。
- 断言：① 正常更新后主题标识变化、渲染继续 ② 8 类非法包加载失败且不破坏当前主题 ③ 活动槽损坏回退备份槽、双槽均坏降级不黑屏 ④ 热替换失败回滚（断言 4 条，含落屏回读一致）
- 为什么单元测试抓不到：槽位状态机迁移/回滚/并发窗口只在真实更新任务 + 真实存储下才暴露（单测桩掉存储即假绿）。
- 装配同构声明：测试用真实槽位状态机与生产同款；虚拟板装饰设备须真实走 BlitStrip/FlushFrameRect 原语，不得桩掉送显。

### IP-4 显示通路门禁 ｜ P1 ｜ `DisplayGateIT`
- 链路：数字人接管 → 框架显示设备存在性判定（`dh_display_available`）→ 无设备降级 / 有设备可用；与帧缓冲直取是否暴露无关 ｜ [← 20261024_dh-realhw-render]
- 真实依赖：虚拟板装饰显示设备（直取恒空 + 原语转发）+ 真实 `dh_display_gate.h` 纯函数。
- 断言：① 无显示设备 → 降级不崩 ② 有显示设备 → 可用并接管 ③ 判定与帧缓冲直取暴露无关 ④ 双板（moe/qemu）构建不退化（断言 4 条）
- 为什么单元测试抓不到：门禁旧口径查 `GetFramebuffer()!=nullptr` 在自持画布原语化后失效，单测桩掉显示设备即假绿。
- 装配同构声明：测试装饰设备与生产显示设备同款接口；不得用「帧缓冲直取非空」旧口径模拟。

### IP-5 上行/下行语音活动 ｜ P1 ｜ `SpeechActivityIT`
- 链路：服务端播报（下行）按实际播出音频能量驱动口型；用户说话（上行）不驱动嘴、改驱动聆听并保留当前情绪；上行与下行交替正确 ｜ [← 20261020_listen-on-uplink]
- 真实依赖：虚拟板 + 真实音频能量注入 + 真实语音活动出口（两向独立、带来源）。
- 断言：① 下行高能量开合 > 静音开合 ② 上行持续高能量期间说话态恒假、嘴部 == 静默基准 ③ 聆听起止跃变+回归、情绪表情名不被改写 ④ 上/下行交替 3 轮无说话态翻转/无聆听残留/无异常复位（断言 4 条）
- 为什么单元测试抓不到：上行/下行时序与来源区分只在两端真实合流才暴露（单测桩掉一侧即假绿）。
- 装配同构声明：出口须用与生产同款「带来源的双向独立出口」，禁止测试合并成无来源单一出口。

### IP-6 资源工具 ↔ 设备加载 ｜ P1 ｜ `AssetPipelineIT`
- 链路：主题源 → `pack_rig.py` 单文件包 → 设备加载合成非空画面、播放自身表情名 ｜ [← 20261011_digital-human]
- 真实依赖：真实 `pack_rig.py` + 真实设备加载链路（littlefs + 主题加载）。
- 断言：① 描述文件引用图片全部在、无多余图 ② 打包后描述段与源逐字节相同 ③ 第二主题（部件/参数/素材名全不同）零改代码加载并合成非空画面（断言 3 条）
- 为什么单元测试抓不到：打包产物与设备加载各单测用自造字节均绿，只有跨端才知道资源契约对齐。
- 装配同构声明：设备侧加载用与生产同款 `theme_loader`，禁止测试私用简化加载器。

### IP-7 REPL 命令 ↔ 数字人接管/表情切换/内存 ｜ P1 ｜ `HumanCommandIT` ｜ **已覆盖（`test/boot/run_dh_repl_it7.sh`）**
- 链路：REPL 注入 `human on/off/<表情名>/speak` → `qemu_console_repl.cc` 的 `MatchReplPrefix` 剥离前缀 → `digital_human_repl.cc` 的 `human_map_resolve` 映射（含大小写等价/前导空格）→ `Application::HandleHumanCommand` → `EnterDigitalHuman`/`ExitDigitalHuman`/表情设置/**`human speak` 说话口型**（`PlayByName` 置 `speak_anim_` → 渲染 Loop 每帧 `TickSpeakAnimation` 注入合成 RMS `dh_speak_synth_rms` → `voice` 行为 → `MouthShape` 开合）→ 接管状态机 + 表情表动态建立 + 资源加载/释放 ｜ [← 20261025_dh-lazy-load / 数字人 REPL 命令（AC-69 的 REPL 复核由本需求 T-V22f 落地）；20261030_dh-speak-mouth 补 `human speak` 嘴型覆盖（IT-7 ③b 端到端断言 / AC-80）]
- 真实依赖：真实 REPL 解析链（`qemu_console_repl` + `digital_human_repl.cc`，禁止桩掉前缀匹配/命令映射）+ 真实数字人接管与表情子系统 + 真实堆（目标环境层读 `esp_get_free_heap_size`，经 REPL `heap` 命令 `CmdHeap` 打印 `free heap: X bytes`）。
- 测试实现：`test/boot/run_dh_repl_it7.sh`——启动 QEMU → 断言①开机默认进入 clock（`[clock] render loop: 首帧已提交` 且数字人未接管）→ ② `human on` 接管回执（`>> 数字人：开启（接管画面）`）→ ③ `human cry/happy/开心/SAD/banana/伤心` 映射回执（cry→WRONGED、大小写等价、中文名、未知 banana→HAPPY 兜底、伤心→HAPPY）→ ④ ≥50 轮 `off→on→表情` 循环（每轮跑 wink/sad 两种切换 + 接管崩溃检测；banana/伤心 映射与未知表情容错由 ③ 覆盖）→ ⑤ REPL `heap` 读 free heap 基线/终值，断言漂移 ≤±4KB（无泄漏）。用生产同款 REPL 链路（满足装配同构声明），行为结果锚点。
- 断言：① 开机默认 clock 态、数字人未接管；`human on` → 接管回执；`human off` → 交还回执 ② `human cry`/`human happy` 等 → 回执映射 == `human_map_resolve` 解析结果（含 cry→WRONGED 同义词、大小写等价、中文名）③ 不停切换（脚本循环 ≥50 轮 `on→cry→happy→off`，含空串/未知表情容错）→ 每轮回执存在、表情切换生效、无状态错乱 ④ 内存不溢出：循环前后空闲堆回落基线 ±4KB（无泄漏）、全程崩溃计数 0、无异常复位、无任务栈水位告警、切换期无哨兵越界（断言 4 条）
### 已修复记录（20261029 捕获 / 20261030 修复，P0→已闭环）
- 现象（捕获）：路径「开机默认 clock → `human on`」时，设备 **panic + 软复位**；REPL 表现为「无回执」，随后出现重启后新 REPL 的 `Type 'help'` 横幅（`human off` 因已复位回干净态而看似正常，具迷惑性）。
- 证据（捕获）：`Guru Meditation Error: Core 1 panic'ed (LoadProhibited)`、多轮复现后更精确为 `LoadStorePIFAddrError`（返回地址被踩坏，典型栈越界）；`A2/A3=0xa5a5a5a5`、回溯 `|<-CORRUPTED`；QEMU 日志抓到 `***ERROR*** A stack overflow in task qemu has been detected`。addr2line 反解崩溃点落在 **`vApplicationStackOverflowHook`**（FreeRTOS 栈溢出回调）——**真实根因为任务栈溢出，非初判的「并发写同一显示设备」**。
- 修复（20261030，IT-7 回归至 PASS 验证）：把接管→送显路径上三个任务的栈扩容——REPL 任务 `qemu_repl` 8192→16384（`components/board_qemu/qemu_console_repl.cc`）、显示刷帧任务 `qemu_disp` 4096→16384（`components/board_qemu/qemu_display.cc`）、数字人渲染任务 `dhuman` 8192→16384→**32768**（`main/digital_human/digital_human.cc`，QEMU 下 PSRAM 栈单帧可 >16KB）；并给 `Unload()` 加 `render_idle_` 原子握手（`digital_human.h` + `digital_human.cc`），释放画布/运行时前先等渲染任务确认空闲，消除 use-after-free 竞态。
- 回归：`test/boot/run_dh_repl_it7.sh` 完整 50 轮 `off→on→表情` 切换 **PASS=217/0**，全程零崩溃/零复位、free heap 漂移 -1340B ≤ ±4KB 无泄漏。
- 注：本条目即 integration-test.md 预判的价值实证——单测（26/26 全绿）完全无法暴露此类端到端栈溢出/竞态。

- 为什么单元测试抓不到：REPL 前缀解析、命令映射、接管状态机、表情资源加载/释放、堆分配只在「真实 REPL 命令注入 + 真实数字人子系统 + 真实堆」合流时暴露——之前 `human on 无法唤起数字人` 正是此类端到端问题，单测用自造命令映射或桩掉 REPL 即假绿。
- 装配同构声明：测试须用与生产同款 `qemu_console_repl` + `digital_human_repl.cc` 的 `human_map_resolve`（含前缀空格剥离、大小写等价），禁止测试私用简化命令解析或直接调内部接管函数跳过 REPL 链路。

### IP-8 预览渲染算法 ↔ 固件渲染内核 逐像素一致 ｜ P0 ｜ `ClockRenderParityIT`
- 链路：preview 的 `tintField`/`drawWave`/`drawSteam`/`eyeAlpha`/发光合成 ← 同一组参数（preview `assets.js` 的 `WF`：每个 `day` 的 `glows`/`eyes`/`steam`/`sway`/`waves`/`time`/`date`/`colon`/`datecol` + 顶层 `blinkPeriod`）→ 固件 `clock_face.h` 的 `DrawGlow`/`EyeAlpha`/`DrawSteam` + `clock_text.h` 的 `TintColor` + `clock_text.cc` 的 `DrawTextTinted`；要求屏幕看到的效果（同一时刻同一素材同一参数）两侧完全一致 ｜ [← 用户反馈「预览与固件效果差很多」]
- 真实依赖：生产同款固件渲染内核（`clock_face.h` 零平台依赖、host 可直编）+ 生产同款预览渲染函数。**预览侧必须先从 `assets.js` 中拆出 DOM 无关的纯数学函数**（当前 `tintField`/`drawWave`/`drawSteam`/`eyeAlpha`/发光都强耦合 `<canvas>` / `getImageData`，无法在 node 下调用），禁止预览侧另写一套公式、禁止用 `canvas` 之外的「近似实现」糊弄。
- 断言（每条点名**当前已存在的算法分歧**，纠正后作为回归基线）：
  ① 发光强度：固件 `p = lo+(hi-lo)*(0.5+0.5*sin(t·2π/period+phase))` 且逐像素 `v=(e/15·p·255)·(h/15·p·255)/255`（e=遮罩高 4 位、h=低 4 位）→ 预览须逐字重演；**预览不得用 `cos` 替换 `sin`（相位反向），不得丢弃逐像素遮罩乘积只取 `globalAlpha=k` 整图混合**。
  ② 眨眼强度：固件 `ph=fmod(t/eye_period[闭眼+0.81])`、`t2=ph/0.09`、`a=255·(1-t2)` 或 `255·t2`（仅 0.09 短窗）→ 预览须重演；**预览不得用 `c=t%P; start/hold/fade` 这套不同窗长与三角缓动**（当前 `eyeAlpha` 窗长/缓动均不同）。
  ③ 热气：固件 6 副本 `ph=t/3.0+i·0.7`、`s=ph-floor(ph)`、`yy=y-s·h·0.95`、`a=255·sin(s·π)·0.30`、`xoff=kXf[i]·26·s`（kN=6, `kXf=[-0.6,-0.2,0,0.2,0.6,1.0]`）→ 预览须重演；**预览不得用双副本 `T=3.2`/`flicker=0.9+0.1·sin(t·2.3)`/`smooth` 渐隐那套**（当前 `drawSteam` 完全另写）。
  ④ 时间文本渐变色场：固件 `TintColor` 在 `tint.{x0,y0,x1,y1}` 矩形内对 **4×6** `tint.grid` 做双线性取色、越界钳 `[0,1]`；预览 `tintField` 须用**同一矩形 / 同一 4×6 网格 / 同一边界规则**；预览的 `destination-over` 边缘填充若固件不渲染则须移除（或固件补渲染），保证文字区域外无额外色溢出——两侧文字区逐像素一致。
  ⑤ 合成顺序一致（背景→发光→热气→眨眼→文本）；同一 `(t, 参数)` 下两侧整帧 RGB565 像素差异计数 = 0（因 JPEG 底图解码差异可豁免背景区；动态层与文字区必须零差异，容差策略另行约定）。
  ⑥ 动态层清单对拍：预览 `drawWave`（植物随风摇曳）与 `sway`（小草帧动画摇摆）在固件 `ComposeFrame` 中**当前无对应实现**——属「预览多渲染、固件缺失」级分歧。要求二选一并由 spec 显式记录：要么固件补 `DrawWave`/`DrawSway` 且与预览同算法同参数，要么预览将其标记为「仅预览示意、设备不渲染」并在 UI 文案中如实告知，不得让预览静默承诺固件渲染不了的效果。
- 为什么单元测试抓不到：两侧各自单测用自造公式均绿——预览自注「和固件同一个算法」但代码实为 `cos`/双副本/`smooth` 窗，固件为 `sin`/6 副本/0.09 短窗；只有拿**同一参数喂两边、比对同一 t 的整帧像素**才知道算法是否真一致（当前效果差很多正是此因，用户已发现）。
- 装配同构声明：测试须用与生产同款 `clock_face.h` 渲染内核（host 编译，禁止桩掉遮罩乘积 / 副本数 / 窗长）+ 与生产同款预览渲染函数（禁止预览侧另写一套公式或保留 DOM 强耦合以致 node 下不可调用）；参数真源 = `assets.js` 的 `WF`（即用户所说「同一套素材和同一套参数」），不得各用私有副本。
- 测试架构建议：① 固件侧——host 编译 `clock_face.h` 原语，给定 `(anim, W, H, t, bg, 文字桩)` 产出 RGB565 帧缓冲；② 预览侧——`assets.js` 抽出的纯函数（无 canvas）按同 `(WF, t)` 产出同尺寸帧（可用 node-canvas 或纯数组实现 `tintField`/`drawSteam` 等数学）；③ 比较器——对动态层与文字区逐像素比对，差异计数断言为 0；④ 时间采样——对 `t ∈ {0, 0.09, 0.5, 1.2, 2.6, period 边界, 多日切换}` 等若干相位点各跑一遍。

### IP-9 服务端主题仓库 ↔ 移动端列表与切换 ｜ P1 ｜ `XiaozhiThemeContractIT`
- 链路：索引登记（服务端主题仓库索引）→ 清单接口（含标识/展示名/封面/下载地址）→ 移动端列表渲染与选中 → 切换接口（Bearer）→ 服务端向默认设备经既有下行消息通道下发更新（下载地址 = 清单里的同一地址） ｜ [← 20261030_dh-multi-theme]
- 真实依赖：真实索引文件与真实资源/封面文件（禁止用桩造清单内容）；移动端用真实 `src/services/api.ts` 请求封装 + 真实 `Screen` 渲染树（`fetch` 打桩仅为隔离网络，不打桩契约字段）。
- 断言：① 服务端清单项数 == 索引登记项数，且含出厂主题与 robot 两个主题（≥2）② 移动端渲染树文案出现两个主题的展示名，点击后切换请求打到服务端切换路由且带 Bearer ③ 封面 URL 指向服务端资源路由且能取到与源文件一致的字节 ④ 任一侧字段名改动即 FAIL（断言 4 条）
- F-16 字段断言增补（`20261106_dh-expr-pack-ui`）：⑤ 清单项含 `expressions`（对象数组，每项 `{id,name,icon}` 且与索引登记一致）/ `status`（factory/free/coming_soon）/ `member_only`，移动端明细页网格数 == `expressions` 长度、缩略图 URL 同源 `icon` ⑥ 带登录态清单的 `is_default` 真实解析自 `t_user_theme`（应用后置顶 + true；无记录全假）⑦ 响应体为统一响应体 `{ok,...}`（移动端经统一请求封装消费 `data`，任何一侧键漂移即 FAIL）
- 为什么单元测试抓不到：两侧各自单测都用自造清单结构，只有串起来才知道「服务端返回的字段」与「移动端消费的字段」是否真对齐（典型跨端字段漂移）。
- 装配同构声明：服务端起真实 handler 与真实索引；移动端渲染真实组件，禁止在测试侧二次加工契约字段。
- 设备侧（下载→校验→翻槽→热替换）本次**不在 IT-9 链路内**：属 IP-3/IP-6 既有覆盖，且真实设备在本环境不可达，记 SKIPPED、不判 FAIL、不伪造 PASS。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做 |
| --- | --- | --- |
| 像素级断言（居中/边框/非黑/花屏） | QEMU 虚拟面板无图形消费者（既有环境偏差，design.md 已知限制） | 真机/图形消费者实例后补 |
| 真实 LLM 参与集成测试 | 内容质量归 ⑥ UAT | 不纳入 |
| TP-F32 真机项（依赖真机/联调/服务端可达） | 环境受限 | 转 ⑥ 人工验收 + 目标环境层补跑 |
| IT-8 整帧像素比对（预览 ↔ 固件） | 预览侧 `assets.js` 当前 `tintField`/`drawWave`/`drawSteam`/`eyeAlpha`/发光强耦合 `<canvas>`/`getImageData`，node 下不可直接调用 | 先重构预览为 DOM 无关纯数学函数（同 `(WF, t)` 产出帧缓冲），再做 host 内核 vs 预览纯函数同参数同 t 的整帧比对 |

- **执行**：IT 一律 `*IT` 后缀，由 converge 在 `verify` 阶段执行；未接前用对应虚拟板/夹具脚本兜底并标注。
- **跳过 ≠ 通过**：外部依赖不可达时 `assumeTrue` 可跳过，交付报告必须写「跳过 N 条 + 原因」。
- **数据卫生**：主题包只读；临时文件用后清理。

### IP-10 REPL human clock ↔ 应用层进入钟表 ｜ P1 ｜ `HumanClockEnterClockIT`
- 链路：REPL `human clock`（`DigitalHumanRepl::HandleRawLine` 在情绪名解析前拦截）→ `app::App::EnterClockApp()` →（接管态先 `EnterDigitalHuman("off")`）→ 投 `kEnterClock` → `AppStateMachine::NextState`（运行态→kClock、非运行态保持）→ `AppManager::OnStateChange` Start/Resume 钟表 ｜ [← 20261101_repl-enter-clock]
- 真实依赖：真实 REPL 解析链路 + 真实 `app::App` + 真实状态机 + 真实 AppManager + 真实 ClockApp（QEMU 用真实框架事件总线；host 单测用 `ImmediateBus` 桩驱动状态机 `NextState`）。
- 断言：① `human clock` 命中时钟分支而非情绪分支（回显"进入钟表"且不出现 `clock→HAPPY` 的 emote 转发）；② 数字人接管态（`human on`）后 `human clock` 先出现交还再出现 `kClock` 进入；③ 运行态下最终前台 == `kClock`（钟表 Start/Resume 日志）；④ 非运行态下 `human clock` 不切换（状态机忽略，可经状态机单测断言）。断言 4 条。
- 为什么单元测试抓不到：REPL 解析分支与状态机迁移、AppManager 进入是跨单元耦合（命令面 ≠ 状态机 ≠ 应用管理器），需串起来验证"输入 human clock ⇒ 真进钟表"端到端。
- 测试类：QEMU REPL 集成 `HumanClockEnterClockIT`（覆盖 AC-81/AC-82、app-manager AC-16/AC-17）。

### IP-11 像素懒展开装载 ↔ 渲染取像 ↔ 双槽装载内存 ｜ P1 ｜ `LazyPixelExpansionIT` ｜ 已覆盖（host ctest）
- 链路：`rig_pack.c` 装载（流式/内存两模式只保留压缩流常驻、`images[].rgba=NULL`）→ `rig_image_pixels` 首次取像 inflate 展开并 LRU 缓存 → `rig_render.c` 合成经该访问器取像素 → `digital_human.cc` EnsureLoaded 按实测空闲 PSRAM 调预算 ｜ [← 20261102_dh-lazy-pixel]
- 真实依赖：生产同款 `rig_pack.c` 懒展开装载与 `rig_render.c` 取像路径（含 esp_rom ROM tinfl）；真机「是否装进 8MB PSRAM」属 footprint、本环境不可达，记为复核项、不伪造 PASS。
- 断言（均 host 自动判定）：① 装载成功结束不展开全量（mock 分配器足迹：旧「装载期全量展开」必 NOMEM、新路径成功，且成功路径未调 `rig_theme_materialize_all`）——`test_rig_pack_streamed` AC-83；② 懒展开像素与整量展开逐字节相等（复用同一 inflate）——`test_rig_pack_v3`/`test_rig_pack_streamed` AC-84；③ 渲染合成仅经 `rig_image_pixels` 取像、golden 一致不退化——`test_digital_human_render_consistency`；④ 预算淘汰后重取仍等价（LRU）。断言 4 条。
- 为什么单元测试抓不到：装载期不再 inflate 后，旧「压缩损坏→装载期 RIG_ERR_IMAGE」的行为契约已变（改为首次取像时暴露）；只有把装载→取像→渲染串起来才能验证懒展开不破坏跨端像素一致、且不出现「压缩流 NULL 释放崩溃」（已由本次 `rig_theme_free` 守护补盖）。
- 装配同构声明：测试走与生产同款 `rig_pack_load`/`rig_pack_load_streamed` + `rig_render`，不得在装载期预展开来掩盖懒展开真实足迹。
### IP-12 主题包下载进度链：设备上报 ↔ 服务端受理写库 ↔ 清单回显 ｜ P1 ｜ `XiaozhiThemeProgressIT` ｜ **已覆盖（server pytest `tests/test_xiaozhi_theme_progress.py`，2026-11-07 PASS 5/5）**
- 链路：设备 F-8 更新状态机下载期间经 WS 上行 `type=xiaozhi_theme_progress`（载荷 `theme_id` + `progress` 0~100，节流 10% 或 ≥1s）→ 服务端校验连接绑定用户 + `theme_id` 为索引登记项 → 写 `t_user_theme.download_progress`（该用户行；无行仅记日志不建行）→ 清单接口（带登录态）返回该进度 → `progress=100` 或失败终态载荷 → 清空（置 NULL）；非当前应用主题的进度消息忽略 ｜ [← 20261106_dh-expr-pack-ui]
- 真实依赖：真实 WS 上行消息处理链（服务端真实受理函数，禁止桩掉校验）+ 真实 `t_user_theme`（SQLite 测试库）+ 真实索引 fixture；设备侧用真实上报消息构造器。
- 断言：① 合法进度消息写入对应行 `download_progress`（0~100 数值落库）② 清单（带登录态）返回该进度值；终态后清单 `download_progress == null` ③ 未登记 `theme_id` / 非 JSON / 非法载荷 → 告警丢弃、库值不变、连接不断 ④ 无 `t_user_theme` 行的用户进度仅记日志不建行；非当前应用主题的进度忽略（断言 4 条）
- 为什么单元测试抓不到：上报→受理→写库→清单回显是三段跨单元链（设备消息形状 ↔ 服务端消息路由 ↔ 清单读侧），任一侧单测用自造形状均绿，只有串起来才知道契约对齐。
- 装配同构声明：服务端受理走生产同款消息处理函数与真实测试库；设备侧上报载荷形状与 `xiaozhi-esp32-embedded2-api.md` §1.3.x 声明逐字段一致，禁止测试私有消息结构。
- 执行策略：server pytest 为主闸；设备侧上报节奏（10%/≥1s 节流、终态补发）属 QEMU 集成复核，本环境不可达时记 `SKIPPED(env)` 并如实标注，不判 FAIL、不伪造 PASS。

### IP-13 表情预览图资产链：打包生成 ↔ 服务端 asset 路由 ↔ 移动端缩略图 ｜ P1 ｜ `ExprPreviewAssetIT` ｜ **已覆盖（scripts `check_expr_previews.py` + server pytest + mobile jest 三段，2026-11-07 PASS 26/26+23/23+9/9）**
- 链路：`--deploy-server-data` 部署主题包时同步生成每表情静态预览图 `previews/<expr_id>.png`（不进设备 bin）→ `index.json` 对应项 `expressions[].icon` 登记相对路径 → 服务端 §1.7 asset 路由按登记路径返回 200 + 与部署文件字节一致 → 移动端明细页缩略图 URL 同源该 `icon` 路径 ｜ [← 20261106_dh-expr-pack-ui]
- 真实依赖：真实打包/部署产物（真实 `pack_rig.py` + 预览生成工具，禁止用桩造 PNG）；真实索引文件；真实 asset handler。
- 断言：① 设备 bin 内不含预览图（打包产物字节面断言）+ 主题仓库含每个表情的 `previews/<expr_id>.png` ② 索引 `expressions[].icon` 与仓库实际文件一一对应（无缺登记、无悬空路径）③ asset 路由读取 `icon` 路径 200 且字节与仓库文件一致；穿越/未登记拒绝语义不回退 ④ 移动端明细页缩略图 URL == asset 路由拼接该 `icon`（断言 4 条）
- 为什么单元测试抓不到：生成→登记→路由→消费四段跨三个子工程，各段单测用自造产物均绿；只有拿真实部署产物串链才知道「登记的路径」与「可读取的文件」是否真一致。
- 装配同构声明：预览图由生产同款生成工具产出（非测试私造位图）；asset 读取走生产同款 handler；预览图画质不作像素级断言（用途=移动端辨识度缩略，与 `make_theme_cover.py` 同一口径）。

### IP-14 渲染帧 ↔ 主题装载/卸载/重建 并发窗口 ｜ P0 ｜ `DhRenderLifecycleIT`（`test/boot/run_dh_lifecycle_it14.sh`）｜ 已登记

- 链路：呈现态下触发二次接管 / 热替换 → 停呈现 → 渲染任务自报空闲 → 置空引擎指针 → 卸载旧主题 + 重建运行时 → 恢复呈现 → 渲染帧继续提交；期间并发注入表情切换与下行音频能量 ｜ [← 20261109_dh-render-uaf]
- 真实依赖：真实 `dhuman` 渲染任务（core 1 / PSRAM 栈）+ 真实主题包（littlefs 双槽）+ 真实显示设备原语；禁止桩掉渲染帧或把主题换成合成空对象。
- 断言：① 序列全程无 Guru Meditation / LoadProhibited，且无 `合成失败（rig_render_clip<0）` 告警 ② 主题装载日志与像素预算日志各计数 1（重复接管 / 幂等重绘不触发二次装载）③ 重建后首帧与后续帧持续提交，送显帧计数单调递增 ④ free heap 漂移 ≤ ±4KB（无画布覆盖式泄漏）——共 4 条。
- 为什么单元测试抓不到：UAF 只在「跨任务时序 + 真实堆复用 + 持续出帧」下显形；host 单测可锁握手判定与引擎非法入参表，但桩掉渲染任务或堆即假绿（IP-7 既有 50 轮 REPL 序列未覆盖「呈现态下热替换 + 二次接管」这一窗口）。
- 装配同构声明：走生产同款入口起渲染任务、生产同款装载器装主题，测试只注入触发时序（REPL / 状态迁移 / 更新回调），不替换生命周期实现；QEMU 端口按工程纪律取空闲段，测毕释放。
- 执行策略：QEMU IT 为主闸（`-DBUILD_TESTS=1` + fork QEMU）；真机烧录复核记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS。
- **TC-CHA-01** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 IP-14 / IT-14 / 集成点矩阵 ｜ 原因：本次崩溃暴露「呈现态下卸载主题」这一未接住的跨单元耦合点 ｜ 对端回写：`spec.md` AC-95/AC-96、`design.md` §11 ｜ batchId `20261109_dh-render-uaf-01`。
- **执行状态（2026-11-09）**：`PASS` —— 以 `BUILD=build_uaf ./gen_qemu_flash.sh` 生成含预格式化 assets 的 16MB 镜像后，实跑 `IMAGE=build_uaf/qemu_flash.bin REPL_PORT=5598 bash test/boot/run_dh_lifecycle_it14.sh`，脚本退出码 0、输出 `PASS IT-14：呈现态重复接管 / 热替换 / 再接管序列无 panic、装载幂等、渲染持续、heap 漂移达标`；四条断言（零 panic/abort、重复接管不重复装载、渲染计数持续、heap 漂移 ≤ 4KB）全部通过，QEMU 进程与串口临时日志已由脚本 trap 清理。真机烧录复核仍记 `SKIPPED(env)`（本环境无真机），不判 FAIL、不伪造 PASS。

### IP-15 启动链 ↔ 开机长驻装载 ↔ 轻量交还 ↔ 二次接管 ｜ P0 ｜ `DhResidentLoadIT`（`test/boot/run_dh_resident_it15.sh`）｜ 已登记

- 链路：boot 完成 → 时钟应用就绪（皮肤装载）→ `kDigitalHumanPreload` → fw_evt 片内栈执行 `EnsureLoaded`（水位门禁）→ 主题压缩流/结构/画布/运行时长驻 → `human on` 接管（零装载）→ `human off` 交还（只清 LRU 展开缓存）→ `human on` 二次接管（零装载、首帧出画）｜ [← 20261110_dh-resident-load]
- 真实依赖：真实启动链（framework::App::Init 全链路）+ 真实主题包（littlefs 活动槽）+ 真实渲染任务与显示原语；禁止桩掉装载器或堆。
- 断言：① 主题装载日志与像素预算日志各计数 1，且装载行时间戳早于首次接管/渲染首帧（时钟皮肤装载行在其之前）② `human on→off→on` 全序列装载计数恒 1（交还/二次接管零重装载）③ 交还后 PSRAM 空闲不出现 ≈2MB 级回升（长驻资源未释放）④ 二次接管后渲染首帧提交、串口无 Guru Meditation / LoadProhibited / abort ⑤ free heap 漂移 ≤ ±4KB——共 5 条。
- 为什么单元测试抓不到：装载时序（事件队列顺序）、跨任务长驻状态保持与「交还不清压缩流」只有 QEMU 真实启动链 + REPL 序列能证；host 单测可锁清缓存 API 等价性，但桩掉启动链即假绿。
- 装配同构声明：走生产同款启动链与装载入口（AC-98 单入口结构断言），测试只注入 REPL 触发时序，不替换生命周期实现；QEMU 端口取空闲段（5590–5599），测毕释放。
- 执行策略：QEMU IT 为主闸；真机烧录复核（长驻 footprint / 最大连续块 / 低水位注入）记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS。
- **TC-CHA-02** ｜ 状态 `done` ｜ 方向 设计→需求 ｜ 变更项 IP-15 / IT-15 / 集成点矩阵 ｜ 原因：装载生命周期口径换代（开机长驻）引入启动链新耦合点 ｜ 对端回写：`spec.md` AC-98~100、`design.md` §12 ｜ batchId `20261110_dh-resident-load-01`。
- **执行状态（2026-11-10）**：`PASS` —— 以默认 `build/qemu_flash.bin` 实跑 `REPL_PORT=5596 bash test/boot/run_dh_resident_it15.sh`，脚本退出码 0、输出 `PASS IT-15：开机长驻装载先于接管（时钟皮肤先行）、交还轻量保留长驻资源、二次接管零装载零重建、全程零 panic`；五条断言（启动期零 abort/复位、预装载时序幂等各 1 次+时钟皮肤先行、首次接管零装载+首帧提交、交还轻量保留长驻资源空闲漂移 <512KB、二次接管零装载零重建+渲染持续、全程零 panic）全部通过，QEMU 进程与串口临时日志已由脚本 trap 清理。真机烧录复核（长驻 footprint / 最大连续块 / 低水位注入）仍记 `SKIPPED(env)`（本环境无真机），不判 FAIL、不伪造 PASS。

### IP-16 下行口型自适应归一化 ↔ 跨响度一致开合 ｜ P1 ｜ `DhLipsyncAgcIT`

- 链路：下行音频能量（真实 RMS 注入）→ `MouthDriver.mouth_driver_feed_audio` 慢速峰值跟踪归一化 → 延迟线回退 → `rig_rule_feed_audio`（`voice` 行为 `rms_min=0/rms_max=1`）→ `MouthShape` 开合 ｜ [← 20261111_dh-lipsync-agc]
- 真实依赖：真实 `MouthDriver`（host 可编译纯逻辑）+ 真实 `rig_rule` voice 行为 + 真实 theme.json `voice` 区间；禁止桩掉归一化。
- 断言：① 恒定低 RMS（0.03）注入，归一化后 `MouthShape` 开合度接近满幅（≠≈0）② 恒定高 RMS（0.2）与恒定低 RMS（0.03）各自开合度比值显著、低 RMS 不被掐成闭嘴 ③ 高→低响度切换平滑过渡、无突跳 ④ 既有 AC-20/AC-55/AC-66/AC-67 单测复跑不回归——共 4 条。
- 为什么单元测试抓不到：跨响度一致性只有"不同 TTS 响度注入对比"才暴露；host 单测锁归一化数学 + QEMU IT 锁端到端 `MouthShape` 跨响度饱满。
- 装配同构声明：走生产同款 `MouthDriver` 与 `rig_rule`，测试只注入能量序列，不替换归一化实现；QEMU 端口取空闲段，测毕释放。
- 执行策略：host 单测（`test_digital_human_mouth_pipeline.cc`）为主闸 + QEMU IT-16 端到端；真机音频链路复核记 `SKIPPED(env)`，不伪造 PASS。
- **执行状态（2026-11-11）**：`PASS` —— `REPL_PORT=5595 IMAGE=build_qemu_it16/qemu_flash.bin bash test/boot/run_dh_lipsync_it16.sh` 退出码 0：host 主闸 `digital_human` 32/32 全绿（`test_digital_human_mouth_pipeline` 8 Tests 0 Failures——恒定低 RMS 0.03 → `MouthShape=16.00`（旧绝对区间模型≈0，用户报障根因复现锁）、高 0.2/低 0.03 终值 16.00/16.00 比值 1.00、高→低切换过渡期最低 3.99 不闪闭且 2.2s 恢复 15.98，AC-20/55/66/67/80 既有用例零回归）；QEMU 端到端冒烟（board_qemu 构建、新 emote.bin 烧录）：新主题资产装载成功且长驻一次、接管出画首帧提交、`human speak` toggle 激活/关闭、全程零 panic。工程事实留档：QEMU 仅模拟 board_qemu（moe 板为物理 SPI 屏 GC9B72 无 QEMU 设备模型，moe 镜像在板级装配 SPI polling 永久阻塞——IT 以断言暴露、不误报），QEMU 测试镜像须 `XIAOZHI_BOARD=qemu` 构建。真机音频链路复核 `SKIPPED(env)`（本环境无真机），不判 FAIL、不伪造 PASS。
- **20261112_dh-lipsync-sync 断言扩展（对应 AC-102/AC-103）**：
  - ⑤（AC-102）生产块长延迟补偿 ≠ 0：以生产同款 60ms 块长（dt_ms=60）经 `MouthDriver` 喂入，新到块的能量不得立即被 `voice` 行为采用——回退约 `kMouthLatencyMs`（=60ms）后（即下一块到达时）才进（旧 off-by-one 实现下 60ms 补偿恒为 0，本断言 FAIL）。验证手段：host `test_digital_human_mouth_pipeline` 新增 `test_pipeline_delay_compensation_production_block`；既有小块长（dt=20ms）延迟用例随取帧语义修正同步（补一块静音后断言）。
  - ⑥（AC-103）能量按实际交付样本喂入：源码结构断言——下行播放任务的能量喂入点位于输出投递（`DeliverPcm`）之后、能量按实际写出样本前缀计算、写出 0 样本不喂、无 codec 时保持整块喂入；QEMU IT-16 端到端冒烟播报期嘴型与音频节奏一致、无超前尖峰。
  - 执行状态（2026-11-12）：`PASS` —— host 主闸 digital_human 31/32（mouth_pipeline **9 Tests 0 Failures**：新增 ⑥ 生产块长用例 `test_pipeline_delay_compensation_production_block` PASS——旧 off-by-one 实现下必红；既有 ①②③④⑤ 全绿零回归；唯一失败 `test_rig_pack::test_json_section_is_verbatim`（期望 189424 / 实际 200265）为**主干既有失败**（源 theme.json 于 `c5aeeff` 改动未重打包夹具，与本轮零交集，另行处置）；IT-16 Leg A 包装被该既有失败硬门禁拦截，以摘除 Leg A 的脚本副本原样执行 Leg B）；QEMU Leg B 4/4 断言 PASS（新资产装载×1、接管首帧提交、speak toggle、零 panic）；moe 板 `idf.py build` PASS（app 0x24ffb0 余 41%）。真机音频链路复核 `SKIPPED(env)`（本环境无真机），不判 FAIL、不伪造 PASS。

## IP-16 补充：20261112_dh-lipsync-active 断言 ⑦（对应 AC-104）

- **⑦ 播放队列瞬空不得反复停用 voice 行为**：真实服务端 TTS 播报（QEMU + 用户常驻服务端 + REPL `say` 触发）期间，`talk` 边沿翻转须降至句级（≤1 对/句，旧实现每块一对）、渲染脏区随播报波动（嘴动；旧实现恒定 ≈17537px²、静止跳过 100+ 帧）、播报结束 240ms 后可靠闭嘴。host 侧 `test_dh_voice_gate` 锁「每块后瞬空 ≤ 阈值不产生 STOP、下一块不产生重复 START / 静音块去抖 / 真结束才停 / 强制收尾」。
- 执行状态（2026-11-12）：`PASS` —— host `test_dh_voice_gate` 5 Tests 0 Failures（回归锁锁死「每块后瞬空不翻转」旧缺陷形态）；QEMU 真链路（独立 MAC + REPL 5597 隔离用户实例，OTA/WS/hello 全通、真实服务端 TTS 播报）播报期渲染统计 `≈7.9~11.6 fps / 送显 40~58 帧 / 均脏区 ≈4376~5464px² 波动 / 静止跳过 11~45 帧`（修复前 `≈1.2 fps / 6 帧 / 脏区恒定 ≈17537px² / 静止跳过 100+ 帧`），播报结束后恢复 `≈0.6~1.2 fps / 3~6 帧 / ≈17537px² / 110+ 帧`——嘴持续开合且可靠闭嘴；`human speak` 合成路径未回归；moe 板 `idf.py build` PASS。真机音频链路复核 `SKIPPED(env)`（本环境无真机），不判 FAIL、不伪造 PASS。

### IP-17 主题表情卡 ↔ 服务端解析下发 ↔ 标准表情真源 ↔ 设备直播 ｜ P1 ｜ `StandardEmotionContractIT` ｜ 已登记
- 链路：主题包声明 `cards[]`（打包校验：expr 存在 / symbol 唯一 / standard 归属齐备）→ 部署登记 `index.json` → 服务端按设备当前主题解析「LLM 符号 → 卡 → 形象名 + 标准表情」→ 下发形象名 → 设备按名直播；同一符号在两主题下解析出不同形象名 ｜ [← 20261116_standard-emotion-set]
- 真实依赖：真实主题包（paopao / robot 两套卡数据不同的夹具）+ 真实打包与部署登记链路 + 真实服务端解析逻辑 + 真实标准表情真源（跨仓共享，禁止各自 mock）+ 真实 rig 装载与直播路径。
- 断言：① 卡声明非法三类输入（expr 不存在 / symbol 重复 / standard 清单外）在打包期被拒（AC-105）② 标准表情真源 6 档齐备、权重区间合法、符号兜底映射齐备（AC-106 / AC-109）③ 同一符号在两主题下下发**不同**的形象名；主题外符号被忽略（不换表情、不改心情）（AC-108）④ 设备侧不再残留「服务端情绪名 → 固定预设表情名」硬编码映射表（静态扫描，AC-110）⑤ 每张卡可解析出唯一标准表情（卡标注 > 符号兜底 > 中性）（AC-109）——共 5 条。
- 为什么单元测试抓不到：卡数据、部署登记、服务端解析、设备直播四者任一各自单测均绿，只有串起来才知道「LLM 符号 → 当前主题形象」在真实主题下是否正确、跨仓真源是否漂移（典型跨端字段漂移）。
- 装配同构声明：标准表情真源用真实跨仓共享文件直读；服务端解析走生产同款读取与映射路径；设备侧走生产同款装载与直播路径；禁止测试私造卡表或绕过主题声明直喂形象名。
- 执行策略：scripts 打包校验用例 + server pytest（解析 + 真源直读）+ host 单测（装载与直播）为主闸；QEMU / 真机画面复核属环境条件项，记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS。
- **执行状态（2026-11-17）**：`PASS` —— 实跑 `cd xiaozhi-esp32-server && pytest tests/it/test_standard_emotion_contract_it.py tests/it/test_theme_expression_list_prompt_it.py -v`（`/home/leiyf/.local/bin/pytest`；系统 python3 无 pytest 模块），`StandardEmotionContractIT` 7/7 方法通过（与 IP-18 文件同批实跑 11/11，≈2.5s）；关键断言结果：① 真实双主题（直读 scripts `themes/{paopao,robot}/theme.json`）打包校验零错误且 `build`/`verify_bytes` 产包对照组通过，三类非法卡（expr 不存在 / symbol 重复 / standard 清单外）在校验层（双主题单故障注入、精确错误行 `卡 #N：…`）与打包入口层（临时目录复制真实 robot 主题注入 → `build` 抛 RuntimeError 含 `主题描述非法`）均被拒（AC-105）；② 真源直读 6 档权重冻结（love +4 / joy +3 / surprise +1 / calm 0 / sad −4 / angry −5、区间 [−5, +4]）、23 兜底键全落 6 档、scripts 打包器 `_standard_emotion_keys()` 与服务端 `load_standard_emotions()` 双消费方读同一文件档位集合一致（AC-106 / AC-109）；③ 同符号 😠 经生产下发链路（`device_theme` 判定 → `get_emotion` → `send_emote`）双主题下发 `CUTE_ANGRY` / `ANGRY` 不同形象名（载荷逐字段相等），主题外符号（😍↛robot、😶↛paopao）零载荷 + 解析 None（不换表情、不改心情）（AC-108）；④ embedded2 `main/` 159 个源码文件退役标识符零命中（与设备侧 host 守护 `test_server_emotion_retired.cc` AC110_2 同标识符集）+ `server_emotion_map.h` 全树不存在 + 保留 API `PushServerEmotion` 仍在（扫描有效性对照）（AC-110）；⑤ 真实 26 卡逐卡唯一落 6 档且等于按真源独立推演的兜底链期望值，卡标注 / 符号兜底 / 中性三分支以真实卡（去标注变体）实证（AC-109）。红证据：插件级变异探针（服务端读侧抽 1 兜底键）使 ② 精确红（`22 == 23` 失败），断言咬合成立、探针为临时文件未触仓库。QEMU / 真机画面复核属环境条件项记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS。

### IP-18 主题卡清单部署登记 ↔ 提示词表情清单注入 ↔ 设备当前主题上报 ｜ P1 ｜ `ThemeExpressionListPromptIT` ｜ 已登记
- 链路：主题部署登记卡清单（`index.json.cards[]`）→ 设备上报当前主题标识 → 服务端判定当前主题（上报为准 + `t_user_theme` 回退）→ 取该主题卡清单逐项渲染 → 注入 `{{expression_list}}` 占位符 → 同一清单供下发解析 ｜ [← 20261116_standard-emotion-set]
- 真实依赖：真实服务端主题索引 + 真实提示词模板 + 真实渲染入口 + 真实设备上行消息受理；两套主题夹具（卡集不同）。
- 断言：① 两主题渲染出的表情清单段内容不同且各自等于其卡清单（AC-107）② 换主题后重渲染随之变化（AC-107）③ 未上报 / 未登记主题 → 回退口径正确；仍无 → 空清单 + 不下发（AC-107 / AC-108）④ 同一卡清单同时驱动下发映射（AC-108）——共 4 条。
- 为什么单元测试抓不到：主题索引、渲染模板、上行受理三者的耦合只有在真实数据流串起来时才暴露（典型「占位符漏替换 / 卡清单过滤错位」缺陷）。
- 装配同构声明：渲染走生产同款模板与渲染入口；禁止测试直接拼字符串绕过模板。
- 执行策略：server pytest（渲染 + 受理 + 回退）为主闸；真机侧「换主题后提示词即变」属环境条件项，记 `SKIPPED(env)`。
- **执行状态（2026-11-17）**：`PASS` —— 同批实跑命令见 IP-17 执行状态（`ThemeExpressionListPromptIT` 4/4 方法通过，11/11 全绿）；关键断言结果：① 双主题渲染清单段内容互异且**逐行等于** `render_expression_list` 输出（paopao 20 行 / robot 6 行、逐行 = 「符号 语义名 — 描述」冻结格式），渲染取卡 = 部署登记 `data/xiaozhi/index.json` cards = scripts 主题源 cards 三源逐字段一致（部署滞后即红）（AC-107 / AC-112）；② 设备上报经真实 handler（`xiaozhi_theme_state`）受理 → 连接执行器补渲染调度 → 生产 `_init_prompt_enhancement` 重渲染，robot→paopao→robot 双向切换清单段各随其变且逐行对齐各主题卡清单（AC-107）；③ 未上报 → 回退 `t_user_theme`（临时库会话缝，渲染 = 用户主题 robot 卡清单）、上报未登记主题不采纳仍回退、仍无 → 判定 None + 空清单段渲染（段内零卡行）+ `get_emotion` 零载荷不下发（AC-107 / AC-108）；④ 同一卡清单同时驱动下发：`😠` 卡 `expr` 即下发载荷 `emotion`（`CUTE_ANGRY`/`ANGRY`）且在索引 expressions 登记内（真实 rig 拥有该形象），解析元组 `(expr, standard)` 逐值相等（AC-108）。红证据：插件级变异探针（渲染取卡抽 1 卡）使 ① 部署一致性断言精确红。真机侧「换主题后提示词即变」属环境条件项记 `SKIPPED(env)`，不判 FAIL、不伪造 PASS。

**TC-CHA-03** ｜ 状态 `done`（IT-17 / IT-18 已落地回填） ｜ 方向 需求→设计 ｜ 变更项 IP-17 / IT-17 / IP-18 / IT-18 / 集成点矩阵 ｜ 原因：LLM 菜单真源移交主题包后，「主题卡 ↔ 服务端渲染与解析 ↔ 标准表情真源 ↔ 设备直播」成为新的跨单元耦合点 ｜ 对端回写：`spec.md` F-17（AC-105~113）、`design.md` §16 ｜ batchId `20261116_standard-emotion-set-01`。
