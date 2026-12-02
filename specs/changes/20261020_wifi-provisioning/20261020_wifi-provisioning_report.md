# 完成报告 — 20261020_wifi-provisioning（配网组件合并总工单，分轮交付留档）

> 与 `requirement.md` 分节一一对应（round 1~15 + 迁移轮）；各轮素材取自旧 `specs/wifi-provisioning/tasks.md` 的勾选证据与旧 `.loop-state.json`（round 3/9 旧档无小节，取证于迁移轮补归档的组件 `tasks/tasks.md` 与 `review/review.md`）。**历史构建数值与运行判定为当轮真实记录原样引用；迁移轮（2026-10-21）为纯文档交付，未执行任何 `idf.py build` / QEMU 运行，不虚构新结果**；SKIPPED / DEFERRED / BLOCKED 判定如实登记，不伪 PASS。组件逐轮机器结论另见 `specs/specs/wifi-provisioning/.loop-state.json`（`history_archive` 字段即按本分节结构归档）。

## round 1（2026-09-17~18）初版：REQ-1~8 → AC-1~8 全 PASS

- **实现**：T-1~T-8 全部落地——`NetworkDevice` 五配网虚函数（基类默认不支持）；`Provision` 三键凭据写入（三写全成功才真，`HasWifiCredential()` 口径不变）；真机板 AP 启停 + 无线栈底座 + 热点名 `Xiaozhi-`+MAC 末 2 字节大写 hex（附带该板 Flash 4MB 补齐，必要依赖，旧偏差①）；应用侧配网服务骨架（通配订阅 `kStateEventBase`、前后态判进出、不支持分支只打印）；装配早于 `kBootComplete`；配置页 `GET /`+`POST /save`（URL 解码、SSID 32/密码 64 上界、先结束 HTTP 再投事件）；演示桩两段（临时手段，用户裁定「真实入口落地后删除」）；构建登记与注释。
- **验证**：V-1 结构断言 AC-1~7 全命中；C-1 双板构建 PASS——默认 QEMU `idf.py build` 通过（`embedded2.bin` 0x67d70、`CONFIG_BOARD_QEMU` 计数 9、`framework::CreateBoard()` 唯一强符号 T @4200fc88），1.75C 有效判定 EXIT=0（板宏 38、波浪编译单元 19、`FLASHSIZE="4MB"`、`embedded2.bin` 0xdcd40），验后恢复默认 QEMU；C-2 AI 自启 QEMU（串口 5597，避开用户占用 5555/5557）日志链路齐备（当时 QEMU 为以太网设备，走「设备不支持配网，跳过配网入口」分支）。
- **收敛**：C-3 [x]——AC-1~AC-8 全 PASS；偏差 ①–⑥ 回写旧 design（含 AC-6 口径临时降级后被回正、固件体积对 `esp_wifi`+`esp_http_server` 敏感留档）；spec 置 `done`。

## round 2（2026-09-18）REQ-9 · QEMU 模拟配网 → AC-9 PASS

- T-9 [x]：`QemuNetworkDevice` 五能力覆写为模拟形态（`SupportsProvisioning()=true`、AP 启停空实现仅打印返回 `ESP_OK`、热点名 `"Xiaozhi-QEMU"`、URL 当时记 `"http://192.168.4.1"`），不触无线栈、不新增依赖；REQ-7「不支持」落点转移至以太网真机/4G（偏差⑦）。
- V-2 [x]（AC-9 + AC-1 口径回正 + 分层零命中回归）；C-1r2 [x]（双板构建）；C-2r2 [x]（QEMU 5597 实跑：`Running -> Provisioning` → `[provision] 配网模式：热点 "Xiaozhi-QEMU"，浏览器访问 http://192.168.4.1` → 退出日志，无真实热点）；C-3r2 [x]，spec 复置 done。

## round 3（2026-09-18）QEMU 配置页地址修正（旧 tasks 无归档小节，迁移轮补记）

- 留档事实：模拟配置页地址由真机 softAP 网关 `http://192.168.4.1` 改为**宿主经端口转发可达的回环地址**（否则浏览器必然打不开，旧偏差⑧），AC-1/AC-6/AC-9/TP-3 地址期望同步回正；该轮实跑「无凭据 → 进配网态 → 配置页提交 → 成功出口 → 运行态」完整链路（为 round 4 行为项的等价代答依据）。旧 `tasks.md` 未立节、旧 `requirements.md` changelog 未记本轮 ⇒ 组件 `tasks/tasks.md` 迁移轮补归档位 T-9b，本分节为其台账对应。

## round 4（2026-09-18）REQ-10 · QEMU 配网模式开关 → AC-10 PASS（行为项可选未实跑）

- T-10 [x]：板级 `Kconfig`（bool 默认 y）+ `sdkconfig.defaults` 置值 + `config.h` 宏映射 + `RequiresProvisioning()` 受 `#ifdef` 分支四处契合。
- V-3 [x]（四处符号齐备——但该断言只查源码字面量、未验宏在编译单元真被定义，**漏检**实现单元缺头包含致 `RequiresProvisioning()` 恒假，由 round 5 偏差⑪修正，固化为「板级宏类判据必须核对构建产物配置头」纪律）；C-1r3 [x]（reconfigure 使开关生效、`#ifdef` 分支编译通过，`embedded2.bin` 0xe3780；1.75C 不受波及）；**C-2r3 [ ]（行为可选未实跑**，以 round 3 已实跑等价链路代答 ⇒ 迁移轮如实登记为条件项 V2）。C-3r4 [x]，spec 置 done。

## round 5（2026-09-18）呈现三缺陷修复（屏上看不到配网指南）→ AC-11 含判定补充【旧勾选矛盾轮】

- 修复面（旧 requirements changelog 记载）：① 真机板字形集补齐（配网文案 + `Xiaozhi-` + `192.168.4.1` 全集）；② `GetApWebUrl()` 按 C3 三重回落不返回空串；③ QEMU 送显「脏标记 + 任务收尾补帧」，判定以面板停留内容为准。
- **旧档状态**：旧 `tasks.md` 本轮 T-11~T-13 与 V-4/C-1r4/C-2r4/C-3r5 **全部未勾**，而旧 `spec.md`/`requirements.md` 头已记 `status: done`——旧文件自相矛盾；且该轮构建结果与抓屏/帧缓冲取证**未在旧档留档**。
- **迁移轮复核**（不虚构，按现码判）：②③ 在位（回落三重分支、脏标记补帧循环，grep 复跑命中）；① 的**载体已换代**——真机字形子集已随字体组件改造移除、文本改由框架矢量字体引擎运行时光栅化（㉖），原判据废止，屏上三行真实可见归真机条件项 **SKIPPED（V2/TP-4）**；组件 tasks 以 `[?]` 口径登记（T-11 [?]、V-4 [?]、C-1r4/C-2r4 [ ] 不虚构、C-3r5 [x] 按现状重述后成立）。

## round 6（2026-09-18）REQ-11/12 · 配网服务上提 framework → AC-13~16【旧勾选矛盾轮，现码判全量落地】

- 交付面：配网事件域发牌（`kProvisionEventBase` + `ProvisionEventId` 两 id + 事件名登记）；服务整体上移 `components/framework/provision/`（命名空间改 `framework`、出口事件改投框架域、析构幂等回收）；`framework::App` 默认装配且启动**早于**应用订阅钩子（保证无凭据启动即进配网态不漏投）；主工程清理（应用事件域两 id 移除、`main/services/provision_service.*` 删除、状态机改订阅框架域迁移规则不变）；框架构建登记三项随迁 + 工程文档同步（AGENTS/README/state-machine）。
- **旧档状态**：旧 `tasks.md` T-14~T-18 与 V-5/C-1r5/C-2r5/C-3r6 **全部未勾**；**迁移轮按现码复核判全量落地**（框架配网层、事件域两点、装配行号对 83<90、`main` 扫描为空、框架构建登记、文档三处已同步），组件 tasks 全部改登 `[x]` 并留痕（㉞①）。
- AC-7 口径自此修订：「框架内 `httpd` 计数 0」随配置页入框架废止，改「无线栈符号 0 + 不引主工程头 + `main` 零残留」（偏差⑭）。

## round 7（2026-09-19）REQ-13 · 配网页可选 WiFi 列表 → AC-17 PASS

- T-19~T-22 [x]：`WifiApInfo` + `ScanWifiAps()`（基类默认清空返回 `ESP_ERR_NOT_SUPPORTED`，框架不引入 `esp_wifi.h`）；`GET /scan` 端点 + `JsonEscape` + 失败/空列表一律合法空数组 + 收发等待放宽 15s；真机板恒 `WIFI_MODE_APSTA`（AP-only 无法扫描）+ `sta_configured_` 守卫 + 阻塞扫描隐藏 SSID 过滤；QEMU 固定三条模拟 AP（`Xiaozhi-Demo-2G/5G`、`HomeWiFi`）。
- V-6 [x]；C-1r6 [x]（默认 QEMU `embedded2.bin` 0xe5340 余 10%、ELF 符号核对选板生效；1.75C 0xe74d0 余 10%，验后恢复）；C-2r6 [x]（QEMU 5597/hostfwd 8098：`curl GET /scan` 返回三条模拟 JSON、guest 日志 `scan wifi (simulated): 3 ap(s)`、`POST /save` 返回「配网成功」→ `kProvisionOk` → 退出（**当时口径**，出口判定随后被 round 8 改为连接事实驱动）、配网态日志无 STA 重连/失败序列）；C-3r7 [x]（AC-14 框架内 `esp_wifi` 计数 0 回归；偏差⑮：扫描阻塞约 1~4s 且信道切换致手机短暂抖动，写入工程约束）。

## round 8（2026-09-19）REQ-14~17 · 连接验证闭环 → AC-18~21 结构 PASS（QEMU 编译 DEFERRED）

- T-23~T-27 [x]：服务新增订阅 `kNetworkEventBase`——active_ 期间收 `kNetworkUp` 投 `kProvisionOk`、收 `kNetworkConnectFailed` 存 `GetLastConnectError()` 重 `Present()` 不退出；`ConnectWifi()`/`GetLastConnectError()` 两虚函数；真机板断开 reason → 文案映射 + 30s 连接总超时 `esp_timer`（`kStaConnectTimeoutMs=30000`）；QEMU 板模拟连接成功（补投 `kNetworkUp`）；页面改函数式 `BuildConfigPage(error)`、保存成功返回「正在连接」页不含「配网成功」。T-28 [x]（**偏差**：设计 C22 演示桩路径经确认不存在，改由 `POST /save` 驱动闭环）。
- V-7 [x]（TP-7 结构断言全命中，行号级证据入旧档：network.h :88/:92、provision_service.cc :172/:206/:209/:404/:319/:324、waveshare_network.cc :45-59/:211/:395/:411、qemu_network.cc :133/:144——行号随后续轮漂移，现锚点归 quickstart §4.2）。
- **未闭环登记（不伪 PASS）**：C-1r7 [ ]（部分）——默认 waveshare `idf.py build` EXIT=0（`embedded2.bin` 0xeaa00、app 分区余 77%），**QEMU 板编译 DEFERRED**（BOARD 硬编码 waveshare，用户决策本轮只验真机板；该缺口由 round 15 真实切板构建闭合）；C-2r7 [ ]（TP-9 QEMU 行为、TP-10 真机均 DEFERRED，本轮无真机）；C-3r8 旧档未勾——迁移轮判 AC-18~21 由 round 10/15 复跑与结构复核判 PASS（组件 tasks 以 `[?]`/留痕归档）。旧 `.loop-state.json` `verify_round8.ac_partial_pass` 原样登记：AC-18 waveshare+框架侧 / AC-19 同 / AC-20 框架侧 / AC-21 waveshare+框架侧。
- 同轮同源 bug（AC-22）：整页 `location.reload()` 清空用户输入 ⇒ 改 AJAX + `GET /status` 状态条轮询（URI 注册 3→4），当轮构建口径同上。

## round 9（2026-09-20）REQ-18/19 · 前端推断成功与持续监听 → AC-23~25 结构 PASS（旧 tasks 无归档小节，迁移轮补记）

- 留档事实：不可达分支「静默忽略」改**推断成功**显绿色状态条；成功后不清轮询定时器；复可达且此前已判成功显橙色「重新进入配网模式」提示；提交改不整页跳转（preventDefault + 异步提交）；四端点集合不变（偏差⑰）。结构面 AC-23/24/25 [x]（组件 tasks 迁移轮补归档 T-28b/T-28c）；**页面显绿条/橙条的人工确认为可选未跑 ⇒ SKIPPED（V2）**。

## round 10（2026-09-20）REQ-20/21 · 重连与失败判定上移 framework → AC-26/27 PASS

- T-29~T-31 [x]：`NetworkFailureKind` 六值枚举 + POD `NetworkDownInfo` + `EmitNetworkDown(info)` 重载（保留无参向后兼容）；板级删 `kStaMaxRetry`/`retry_count_`/断开分支重连与自行投失败，断开/超时只广播带分类事实 + `MapToFailureKind`；框架 `sta_retry_count_`/`kStaMaxRetry=5` 接管——确定性分类（密码/认证/无AP/超时）立即投 `kNetworkConnectFailed` 不重连，临时/未知有限重连，新一轮保存清零。
- V-8 [x]（TP-12 双向断言全命中，板级残留扫描为空）；C-1r8 [x]（TP-13 双板构建 EXIT=0，waveshare `embedded2.bin` 0xeb810、app 分区余 77%）；C-2r8 [x]（编译验证通过；**真机即时红条 TP-14 为可选未跑 ⇒ SKIPPED（V2）**）；C-3r10 [x]（回归：AC-1~25 不受影响，`kNetworkConnectFailed` 下游契约保持——状态机运行回退 app_state_machine.cc:100、配网失败呈现；payload 向后兼容）。**收益：密码错误体验由约 44s 降为即时**（进 SC）。连带使旧 AC-21「板级超时即投连接失败」措辞失效（迁移轮 ㉚ 对齐）。

## round 11（2026-09-20）配置页脚本 bug 修复 + 去冗余 → AC-28 PASS

- T-32 [x]：① `POST /save` 的 `.then` 检查 `r.ok`，400 时显红条「保存失败，请重试。」+ `phase='error'` + `stopPoll()`（修「卡在正在连接」）；② 移除可点按钮列表、仅留 `<datalist>`。V-9 [x]、C-1r10 [x]（双板 EXIT=0）、C-3r11 [x]（AC-1~27 回归不破坏）。
- 后轮修正留档：② 判据被 round 13 废止（原生下拉实测不弹出），AC-28② 现判据为「两套点选机制并存且不互相覆盖」（编号不动）。

## round 12（2026-09-20）提交按钮防重复点击 → AC-29 PASS

- T-33 [x]：提交后置 `btn.disabled=true`，400 失败置回可重试，成功/网络异常保持禁用。V-10 [x]、C-1r12 [x]、C-3r12 [x]（AC-1~28 回归不破坏）。迁移轮复核（㉔）：旧锚点 `btn.disabled=false` 字面在现码不存在（现为另一引用名），AC-29 判据重述为「置真于提交前、置回于失败与重配分支」。

## round 13（2026-09-20）恢复可点击 SSID 列表 + 引导语 → AC-30 PASS

- T-34 [x]：每 AP 渲染 `<button>`、`textContent` 防注入、点击填入 `#ssid`、数量引导语；`<datalist>` 保留为补充；端点契约不变。V-11 [x]、C-1r13 [x]、C-3r13 [x]。

## round 14（2026-09-21）REQ-22 · 退出配网不自伤断网 → AC-31（跨组件交叉项；结构 PASS、运行级 SKIPPED）

- C24/C25 [x]（旧档用 C 编号，原号保留）：板级 `StopConfigAp()` 已配网分支只切 `set_mode(STA)` 关 AP、保留连接与 IP、**不**同步 `esp_wifi_connect()`（与异步断线竞态会被驱动拒为 no-op）；框架 `exiting_` 门控 + `exiting_timer_`（5s 量级兜底）——收成功向 `kNetworkUp` 先关热点置门控暂不放行 `kProvisionOk`；门控内 `kNetworkDown` 判自伤直接 `ConnectWifi()` 自愈（不走失败判定/重连计数）；post-heal `kNetworkUp` 才投 `kProvisionOk`（时序前置）；超时兜底尽力重连并照样切 Running；进入配网态复位门控；`Exit()` 保留关热点作幂等安全网（偏差⑳）。
- V-12 [x]（TP-15 结构断言）；C-1r14 [x]（TP-16 双板构建 EXIT=0）；**V-13 [ ]（TP-17 运行级「退出后不再 就绪→断开→永久失联」待验，无真机 ⇒ SKIPPED，不构成未落地）**。
- 跨组件：本项即 ota 组件 F-5 生命周期门控的前置依赖，ota 侧以本组件 tasks T5 与 ota 台账 U-3 登记「已落地」；旧 AC-31 第①条措辞与现码冲突，迁移轮按现码与两侧证据重写判据（㉗/DEC-1），两组件判定一致、无矛盾。

## round 15（2026-09-21）REQ-23 · 看门狗不误报健康链路 → AC-32 PASS（三重守卫 + 验证口径修正）

- T-35~T-37 [x]：① `TryStartSta()` `up_==true` 短路——重播 `EmitNetworkUp()` 后 `return`，位于武装看门狗与 `esp_wifi_connect()` 之前；② `ConnectTimeoutHandler()` 到期先 `IsUp()` 自清（不设 `last_error_`、不投 `kNetworkDown`）；③ 框架 `OnExitingTimeout()` `net->IsUp()` 守卫——健康跳过重连直接投 `kProvisionOk`。
- V-14 [x]（TP-18 三处守卫命中，旧行号 waveshare_network.cc:177-179/:441-442、provision_service.cc:379-383，现锚点归 quickstart §4.2）；C-1r15 [x]（TP-19 **真实切板**双板构建：默认 waveshare EXIT=0；`XIAOZHI_BOARD=qemu idf.py reconfigure`（确认 `BOARD = qemu`）+ build EXIT=0 + `build/config/sdkconfig.h` 命中 `CONFIG_BOARD_QEMU_PROVISIONING=1`，验后恢复默认板）。
- **流程级发现（㉑）**：既往「`XIAOZHI_BOARD=qemu idf.py build`」在已有产物时不触发 reconfigure、实际仍编 waveshare——**假绿**；口径修正固化为 quickstart §1 纪律。
- **V-15 [ ]（TP-20 真机复现路径可选未跑 ⇒ SKIPPED）**。C-3r15 [x]（AC-32 PASS；AC-1~31 回归不受影响；偏差 21 记「按设计落地，无行为偏差」；spec/requirements 复置 done）。

## [migration+realignment] 20261020_wifi-provisioning 结构迁移 + 实现对齐（2026-10-21 交付）

- **交付**：旧四文件 → 聚合根五件套 `specs/specs/wifi-provisioning/`——`spec/spec.md`（status: **done**：REQ-1~23 全部已落地；真机运行级条件项 TP-4/TP-10/TP-14/TP-17/TP-20 记 **SKIPPED 不判 FAIL**；REQ→F 映射表 + F-1~F-10 + P-1~P-4 + SC + 工程约束 + 验收原则 + 验证状态汇总表）、`plan/unittest.md`（TP-1~25）、`spec/checklists.md`（迁移轮分节已闭环留痕、**无残留未答 CHK**）、`plan/` 五份（plan.md / data-model.md / **embedded2-api.md 符号单点真源（40KB，§4 偏差与对齐记录 ㉒–㉞）** / quickstart.md / checklist.md DEC-1/DEC-2）、`tasks/tasks.md`（历史 15 轮原号归档 + 迁移轮 T-38~T-41 + 未闭环 V1~V4）、`review/review.md`（十五轮 + 迁移轮审核留档）、`.loop-state.json`（status=done + history_archive 逐轮 + last_verify）。**本台账（requirement.md + 本报告）为 T-38 承诺文件，系组件侧交付后补建**——时序如实登记：组件侧先已把本目录当作已交付引用，目录由 2026-10-21 本任务落地补齐，引用自此成立。
- **组织重切**：REQ 按能力域单一维度重切 F-1~F-10；**AC-1~32 原号零变更**、新增 AC-33~37（补录：连接不支持回落 / 重初始化幂等 + netif 预建 / 配网态 got-IP 源头抑制 / 退出自愈有界兜底 / 32·64·1024 三上界）；TP-1~20 原号 + TP-21~25；F 正文与 AC 判定句零实现符号、命令统一归 quickstart（消除旧 spec/design 命令双写）。
- **对齐核实（代码为唯一事实源；9 处漂移 + 2 处补记，㉒–㉞）**：①默认板翻转为 qemu 致旧构建口径失效（历史构建值照旧留档）；②配置页请求载体 fetch→统一 XHR 封装，5 处字面锚点换代（AC-17②⑤/22/25/28①/30）；③AC-29 按钮锚点重述；④AC-12 诊断日志文案换代（现「启动模式: 配网模式/非配网模式」）；⑤AC-11① 字形子集判据废止（矢量字体引擎，归 font-render）；⑥**AC-31 旧文冲突对齐并判已落地**（DEC-1）；⑦虚拟板开关入库取值未置位——判据重述、差异转 V3（DEC-2，配置态差异非实现缺失）；⑧真实重配网入口落地、演示桩措辞废止；⑨AC-21 超时投递形态承 round 10；补记⑩第三板型继承默认不支持（REQ-7 落点）、⑪五项已在码无 AC 承载 → AC-33~37/TP-21~25。
- **旧档矛盾留痕校正**：旧 `tasks.md` round 5/6/8 多项已落地却未勾、round 3/9 无归档小节、旧头 `status: done` 与未勾项并存——按现码复核，勾选口径修正为 `[x]/[?]/[ ]`，组件 `.loop-state.json` 统一记 done + 明确 SKIPPED 清单，spec 验证状态汇总表逐组标注状态来源。
- **静态复跑（本轮唯一执行的验证）**：结构断言全部命中——分层（main 零残留、框架 `esp_wifi` 计数 0、不引主工程头、板级重连残留空）、事件域两点、装配时序行号对（83 早于 90）、四端点注册计数 4、凭据三键与三上界、呈现与回落、页面新锚点（四色状态条/防缓存/textContent）、连接闭环与不支持回落、结构化 reason 与确定性不重连、AC-31 门控定时器三点与流程序、AC-32 三守卫、AC-35/36 抑制与有界兜底。**构建与运行未执行（纯文档轮，不动码不改配置），未虚构任何新结果**；历史构建数值按轮原样留档。
- **交叉一致性自证**：AC-31/REQ-22 与 ota 组件登记证据（ota tasks T5、ota 台账 U-3、ota spec F-5 前置依赖）逐点一致判已落地，不存在一侧判已落地另一侧判未落地。
- **合规**：依赖方向 `main → board_<x> → framework` 未回退；本轮未做 git 写操作、未编辑共享索引、未删任何文件。
- **未闭环（转组件 tasks）**：V1 AC-31/AC-32 运行级补跑（TP-17/TP-20，需真机；补跑后回写 ota U-3）；V2 真机/人工可选条件项（TP-4/10/14 + round 4 C-2r3 / round 5 C-2r4 / round 9 显绿条人工确认，判据层已固定无需改文档）；V3 虚拟板配网开关入库取值人工裁定（恢复开启 or 保留注释 + quickstart 明示须 reconfigure）；V4 host 可测性候选（表单解析/JSON 转义抽纯逻辑走 host ctest，随后续改动顺带）。
- **收口边界（移交人工）**：`specs/specs/specs.md`、`specs/changes/changes.md`、`specs/README.md` 索引指向改写与旧 `specs/wifi-provisioning/` 目录处置未执行；新旧并存期间权威口径以 `specs/specs/wifi-provisioning/` 为准。
- **人工终审**：待用户复核迁移三处口径变更（组织重切、判据锚点换代、AC-31 冲突对齐），其余为留档。
