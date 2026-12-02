# 跨单元集成测试设计：sleep（睡眠模式）

> **20261028_specs-rewrite 注记**：自 plan/unittest.md 改写为跨单元集成测试设计（IP-n/IT-n）；旧 TP-F1~F48 / TP-B1~B15 / TP-S1~S3 / TP-P1~P4 / TP-SV1~SV5 / TP-X1~X3 与 UT-1~UT-79 编号全保留，映射见文末。UT 用例清单不复制（单元测试从 AC 派生、以代码为准），UT 承载的跨单元断言要点已吸收进各 IP 小节。
> 宪法符合性：沿袭 design.md 门禁结论（通过）。

## 分工与边界

- **单元测试**：从 `./spec.md` 每条 AC 就地派生，测试名带 AC 号；host 单元测试（脏矩形刷新面积、资源换栈、帧率边界内部集成入口断言等，原 TP-F2/F3/F6/B3）与静态断言组（无本地音源符号零命中 TP-F13 等）归此，判据命令唯一落点 `./quickstart.md`。
- **本份测什么**：跨单元耦合——睡眠渲染管线（脏矩形↔双缓冲↔帧率）、音频分流路由（transport route↔睡眠管线↔对话下行互斥/duck/续播）、命令接口双通道一致性、`self.sleep.*` 协议面、状态机编排、手势入口、服务端主题下发/推送、云端工具入口与定时配置、端到端主线。
- **不测什么**：业务可用性与界面操作细节（归 ⑧ 用户验收）；单单元内部分支（归 AC 派生单测）；移动端界面视觉细节（设计份 `./xiaozhi-esp32-mobile-ui.md` 承载，用例随移动端立项另补）。
- **谁跑**：host 单测/静态断言由 ③ IMPLEMENT / ④ CONVERGE 执行（命令见 `./quickstart.md`）；服务端集成 pytest 同；虚拟板条件项 / 真机条件项按环境条件执行、不满足记 `SKIPPED(env)`；**端到端 IT-9 与三端真实链路 IT-12 为本轮必做，由测试进程自行拉起真实服务端全栈与 QEMU 并在结束时停止，环境任一环节不满足即 FAIL**（20261108_sleep-real-e2e 纠偏口径 / 用户 CHK-6、DEC-6）。
- **子工程分节**：xiaozhi-esp32-embedded2（IP-1~IP-6、IP-8 设备侧）；xiaozhi-esp32-server（IP-7、IP-8 服务端侧、IP-9）；跨子工程契约两侧各自落地、主责端以层级列为准。

## 集成点矩阵（硬门禁：缺口必须为 0）

| # | 单元 A ↔ 单元 B | 靠什么耦合 | 现状 | IT |
| --- | --- | --- | --- | --- |
| IP-1 | 动画引擎 ↔ 双缓冲送显 ↔ 熄屏/时间文字叠加 | 每帧仅推送改动区域、稳态帧率 ≥10fps、切场景资源整体切换 + 时间轴复位、退出恢复进入前界面、熄屏停动画亮屏恢复、时间文字每分钟更新/未校时占位/不遮挡主体；场景资源缺失/损坏失败返回不崩溃、部分缺失降级 | host 单测判据在位；虚拟板帧计数/帧间隔统计条件项（原 TP-F1~F8、TP-P1/TP-P2） | IT-1 |
| IP-2 | transport route 分流 ↔ 独立睡眠音频管线 ↔ 对话下行（duck/续播） | 睡眠音乐帧带路由标记下发（起播突发与实时续泵两路径一致）；非睡眠态/对话态裸帧改走对话下行不驱动睡眠管线、两态互斥播出不争用 codec；music stop 队列清空、唤醒 duck 期间不播、对话结束续泵恢复、解码欠载/爆音观测；唤醒→对话→回睡眠续播续时不重置、仅上报 playing/resume | host/服务端判据在位（原 TP-SV4/F9~F12/F45/B8/F27/F46） | IT-2 |
| IP-3 | 命令接口（USB 串口 + qemu REPL 双通道）↔ 参数校验 ↔ 持久化 | 命令集（volume/brightness/timer/screen）逐条 ok 应答、短形式与等价 JSON 一致、双通道同命令行为一致；音量/亮度 0..100、定时 0..1440（0 取消）、未知命令/参数/非 JSON 不崩溃；超长行/控制字符/非 UTF-8 定长截断不越界；timer 到点自动退出 | host/虚拟板判据在位（原 TP-F14~F16/B4~B7/B11/S1/P4） | IT-3 |
| IP-4 | `self.sleep.*` 协议面 ↔ 状态机 ↔ 上报 | start 受理即应答、url 非法拒绝；场景标识映射与未知回落默认；duration 到点自动退出上报 timeout、0 不限时；stop 退出上报 stopped/manual；duck/resume 全序列；睡眠态忽略遗留 TTS 起播信令；sleep-state-changed 三字段完整；通道断开退出上报 error；场景空/未知/大小写边界；duration 0/1/1440/1441/负值边界；manifest 仅 http(s) scheme 防穿越 | host/服务端判据在位（原 TP-F23~F30/B1/B2/S2） | IT-4 |
| IP-5 | 睡眠态状态机 ↔ 前台应用/数字人/会话编排 | 运行态进入、退出回进入前运行态；进入时前台暂停、数字人交还、表盘独占；唤醒词触发退出；会话态先结束会话再进入（三子态均受理）；退出幂等（重复退出不重复上报/二次迁移）；退出清理解码/播放队列残留、无遗留音频意外播出；反复进出 10 次无泄漏 | 判据在位（原 TP-F17~F22/B9/B10/S3） | IT-5 |
| IP-6 | 手势入口（BOOT 长按/单击）↔ keymap 归一 ↔ 睡眠语义 | 长按进入/退出、单击切场景（含循环回首）、非睡眠态单击保持唤起语义、启动态/配网态按键不触发睡眠；REPL 注入与 BOOT 手势等效 | 虚拟板条件项（原 TP-F31~F35） | IT-6 |
| IP-7 | 服务端主题清单/下载路由 ↔ 设备 Discover/双槽热替换 | `/xiaozhi/sleep/list` 每项携带 theme_pack_url 且地址由下载路由正确推导；新主题条目后设备枚举/可切换/可呈现；清单不可达仅用已下载、无已下载包纯时钟兜底；未知/空标识拒绝且当前主题保持；`update_sleep_theme` 推送经设备消息通道下发（报文与数字人更新同款）、下载+翻槽+热替换不重启；主题推送工具地址仅 http(s)；服务端既有能力不回归 | 服务端 pytest + 设备侧判据在位（原 TP-SV1~SV5/F40/F44/B15） | IT-7 |
| IP-8 | 云端工具入口/睡眠配置 ↔ NVS 持久化 ↔ 定时进入 | 睡眠进入/退出工具可被云端调用生效；config 工具主题/时长/光度/自动进入写入即时生效、持久化重启仍生效、非法值拒绝原值保持；定时进入到点（非会话运行态）自动进入并上报 playing/start、会话中跳过本次、与 duration 定时退出相互独立；自动进入时刻边界（`24:00`/`12:60`/非数字/空串拒绝、`00:00`/`23:59` 接受）；未写入配置取默认值（雨夜/0/100/关闭）；系统未校时定时不触发不误进 | 判据在位（原 TP-F41/F42/F47~F49/B12~B14） | IT-8 |
| IP-9 | 端到端主线（P-1 服务端发起 / P-2 本地发起 / P-3 命令通道）↔ 真实服务端联调 | 服务端发起睡眠端到端、本地发起无声表盘端到端、命令参数序列端到端；真实服务端 sleep 接口触发 start/stop 与音乐流对拍设备侧状态序列与上行报文 | 端到端**必做**（20261108 纠偏）：真实服务端 + QEMU 设备 + 移动端真实请求，环境缺失即 FAIL 不 SKIP（原 TP-F36~F38/X1） | IT-9 |
| IP-10 | 服务端下载路由 ↔ 设备端下载器 ↔ assets 双槽 ↔ 表盘呈现 | 睡眠态发现活动槽缺该场景底图 → 后台下载**单文件主题包容器** `sleep_<scene>.sltp`（一次 GET）→ 容器级校验（magic/version/count/total_size/条目 CRC/整包 CRC/必需条目）+ 条目内容级校验（底图 360×360·4:4:4 / SFXZ 头）→ 解包落 standby 槽（bg.jpg / fx.fxz / scene.json）→ NVS 翻槽 → 到货热替换重绘；下载失败/校验不通过/离线 → 不翻槽、保留旧主题、以纯时钟兜底；下载不阻塞睡眠态进入 | 设备侧 host 单测 + QEMU 目标端像素判据在位；**真实网络下载为条件项**（QEMU 无网络） | IT-10 |
| IP-11 | 服务端容器产物（打包工具）↔ 设备端容器解析器 ↔ 场景定义跨端一致性 | 服务端打包工具产出的 `.sltp` 字节须被设备端**同一判据**接受（结构判据 + 必需条目 + 条目内容级判据）；容器内 `scene.json` 场景定义须被设备端解析为引擎可消费场景（type/rect/p/stars/keys 装配正确）；打包工具自校验与设备端判据同口径（两端任一改动须同步）；设备端出厂**零主题资源**（权威副本只在服务端） | 服务端 pytest（独立解析器校验字节）+ 设备端 host 单测（判据逐条 + 场景定义解析）均在位；**真实网络下发为条件项** | IT-11 |
| IP-12 | 移动端 ↔ 服务端 ↔ QEMU 设备端 三端真实链路 | 真实 JWT 语义请求 → 服务端五端点真实受理 → 默认设备解析 → 设备 WS 下发 `self.sleep.start/stop` → QEMU 真实固件受理并上行 → app WS `sleep` 帧回填；统一响应体 / 设备地址 / 绑定 / 推送帧 / 主题三态 / 服务端定时 / 两真实场景 / 设备登录态八处断点只在真实装配下显形 | **必做**（20261108 纠偏 + 13 条答复）：禁用 sim / 假 conn / 预置应答 / 契约对拍，测试进程自启动真实环境，环境缺失即 FAIL | IT-12 |
| IP-13 | 移动端播放控制 ↔ 服务端泵/计时状态机 ↔ 设备 MCP ↔ app WS 推帧 | 暂停→恢复共用同一泵、白噪播放态重发、终止真实停设备、失败回滚与提示、起播场景来源与 pack≡scene；暂停帧不带 `remain`、终止帧重置剩余 | server `tests/test_sleep_playback_controls_it.py::TestSleepPlaybackControlsIT` + mobile `__tests__/it/SleepPlaybackControlsIT.test.tsx`（2026-11-11 断言①~⑥ 实跑 PASS；2026-11-12 增断言⑦⑧与请求形状订正后复跑，见变更日志） | IT-13 |
| IP-14 | 用户暂停意图：移动端 ↔ 服务端下发/MCP ↔ 设备暂停态 ↔ 数字人交还自动恢复入口 ↔ app WS 推帧 | 主动暂停先下发设备再停泵推帧，设备 duck + 停动画 + 上报 `paused/pause`；暂停期间数字人交还与表情推送不得上报 playing/解 duck；服务端用户暂停态不被迟到上报覆盖；恢复按序下发并续泵重建计时；重复指令幂等；旧设备降级不报错 | 待 ③ IMPLEMENT 落地（server `tests/it/` + QEMU 固件运行观测；本轮仅设计） | IT-14 |

### IP-1 睡眠渲染管线 ｜ P1 ｜ host 单测 + 虚拟板（条件项）
- 链路：动画引擎逐帧渲染 → 脏矩形并集 → 双缓冲 BlitStrip/FlushFrameRect → 显示提交；场景栈切换；熄屏/时间文字叠加 ｜ [→ 20261021_sleep-mode]
- 真实依赖：真实渲染内核与显示提交路径（虚拟板帧计数/帧间隔日志统计）
- 断言：① 稳态动画仅推送改动区域、帧率 ≥10fps（原 UT-1/TP-F2、UT-68/TP-P1）② 切场景整体换栈 + 时间轴复位（原 UT-2/TP-F3）③ 进入/退出/熄屏/时间文字呈现组（原 UT-18/19/21/22/TP-F1/F4/F7/F8）④ 场景资源缺失降级（原 UT-20/TP-F5）⑤ 切换到首帧 ≤3s（原 UT-69/TP-P2）⑥ 无任何主题包可用时以纯时钟（占位底图 + 时间文字）呈现进入、时间文字随内容更新、且 Show 失败语义（AC-5）不回归（F-1 AC-11，2026-10-30 新增）——断言 6 组
- 为什么单元测试抓不到：渲染→并集→提交→呈现的通路与帧率只有真实送显链路可见
- 装配同构声明：脏矩形锚生产渲染内核输出，不以假帧替代
- 回填测试类（IP-1 断言 ⑥，2026-10-30）：`main/test/test_sleep_dial_qemu.cc::sleep_dial_missing_theme_falls_back_to_clock_only_ac11`（QEMU 目标端真实显示通路，随 `test/boot/run_dh_render_ut.sh` 运行；对真实送显像素断言：底图区整行均匀且非黑、文字带有字形且随内容变化、送显计数增长。实测 PASS）

### IP-2 音频分流与续播 ｜ P1 ｜ host + 服务端集成
- 链路：服务端音乐流（路由标记）→ transport 分流 → 独立睡眠管线 → 播放；对话态 duck/续泵；唤醒续播 ｜ [→ 20261022_sleep-mode 增轮 / 20261021_sleep-mode]
- 真实依赖：真实 transport 路由与音频管线（服务端 pytest 驱动真实帧序列）
- 断言：① 睡眠帧路由标记两路径一致、语音帧不受影响、协商模式下不被丢弃（原 UT-6/TP-SV4）② 非睡眠态裸帧走对话下行不驱动睡眠管线（原 UT-15/TP-B8）③ 音频通道分离两态互斥（原 UT-52/TP-F45）④ music stop 清队列/duck 不播/续泵恢复/欠载观测（原 UT-23/24/25/70/TP-F10/F11/F12/P3）⑤ 唤醒回睡眠续播续时不重置（原 UT-14/TP-F46）——断言 5 组
- 为什么单元测试抓不到：分流→管线→播出的路由接续与两态互斥跨 transport、音频、应用三单元
- 装配同构声明：路由值与设备侧约定严格一致（契约对拍），不放松标记校验

### IP-3 命令接口双通道 ｜ P1 ｜ host/虚拟板
- 链路：USB 串口 / qemu REPL → 命令解析 → 参数校验 → 动作执行 → ok/error 应答；持久化 ｜ [→ 20261021_sleep-mode]
- 真实依赖：生产同一命令解析器（双通道共用）
- 断言：① 命令集逐条 ok（原 UT-27/TP-F14）② 短形式与 JSON 一致（原 UT-28/TP-F15）③ 双通道一致（原 UT-29/TP-F16）④ 音量/亮度/定时边界组（原 UT-58/59/TP-B4/B5）⑤ 未知命令/坏输入组（原 UT-60/61/TP-B6/B7）⑥ 注入面（超长/控制字符/非 UTF-8 定长截断）（原 UT-72/TP-S1）⑦ timer 到点自动退出（原 UT-64/TP-B11）⑧ 应答时延 ≤200ms（原 UT-71/TP-P4）——断言 8 组
- 为什么单元测试抓不到：双通道共用同一解析器的「行为一致」是装配性质
- 装配同构声明：两通道走生产同一解析入口，不私建测试解析器

### IP-4 协议面 self.sleep.* ｜ P1 ｜ host/服务端
- 链路：`self.sleep.start/stop/config` → 状态机受理 → sleep-state-changed 上报；定时到点/duck/resume/通道断开分支 ｜ [→ 20261021_sleep-mode，兼容原服务端协议]
- 真实依赖：生产报文构造与解析（服务端 pytest 驱动）
- 断言：① start 受理即应答、url 非法拒绝（原 UT-36/TP-F23）② 场景映射与回落（原 UT-37/TP-F24）③ duration 到点 timeout/0 不限时（原 UT-38/TP-F25）④ stop 上报 stopped/manual（原 UT-39/TP-F26）⑤ duck/resume 全序列（原 UT-40/TP-F27）⑥ 忽略遗留 TTS 起播信令（原 UT-41/TP-F28）⑦ 上报三字段完整（原 UT-42/TP-F29）⑧ 通道断开退出上报 error（原 UT-43/TP-F30）⑨ 场景/duration 边界（原 UT-56/57/TP-B1/B2）⑩ manifest scheme 校验（原 UT-73/TP-S2）——断言 10 组
- 为什么单元测试抓不到：协议受理→状态迁移→上报的次序跨协议层与状态机两单元
- 装配同构声明：报文结构与既有数字人更新同款（契约对拍），不另造报文形

### IP-5 状态机编排 ｜ P1 ｜ host/虚拟板（部分条件项）
- 链路：进入（前台暂停/数字人交还/表盘独占）→ 睡眠态 → 退出（恢复/幂等/清理）｜ [→ 20261021_sleep-mode]
- 真实依赖：真实状态机与前台应用生命周期
- 断言：① 进入/退出恢复（原 UT-30/TP-F17）② 前台暂停/数字人交还/独占（原 UT-31/TP-F18）③ 唤醒词触发退出（原 UT-32/TP-F19）④ 会话态先结束会话（三子态受理）（原 UT-33/63/TP-F20/B10）⑤ 退出幂等（原 UT-34/TP-F21）⑥ 退出清理队列残留（原 UT-35/35→TP-F22、UT-74/TP-S3）⑦ 反复进出 10 次无泄漏（原 UT-62/TP-B9）——断言 7 组
- 为什么单元测试抓不到：睡眠态与前台/数字人/会话的接管交接跨四单元生命周期
- 装配同构声明：接管语义与 digital-human/app-manager 既有契约互引不重复计号

### IP-6 手势入口 ｜ P1 ｜ 虚拟板（条件项）
- 链路：BOOT 长按/单击 → keymap 归一 → 睡眠语义（进入/退出/切场景）；REPL 等效注入 ｜ [→ 20261021_sleep-mode / 20261021_sleep-mode（board-moe 手势）]
- 真实依赖：真实虚拟板按键注入通道与 keymap
- 断言：① 长按进入/退出（原 UT-44/TP-F31）② 单击切场景含循环（原 UT-45/TP-F32）③ 非睡眠态唤起语义不回归（原 UT-46/TP-F33）④ 启动态/配网态不触发（原 UT-47/TP-F34）⑤ REPL 注入与 BOOT 手势等效（原 UT-4/TP-F35）——断言 5 组
- 为什么单元测试抓不到：按键→归一→语义出口的投递链跨输入与状态机两单元
- 装配同构声明：REPL 注入走生产等价通道（与 board-moe 手势同源语义）

### IP-7 服务端主题下发与推送 ｜ P1 ｜ 服务端 pytest + 设备侧
- 链路：`/xiaozhi/sleep/list`（theme_pack_url）→ 设备 Discover 缓存枚举 → 下载 → 双槽热替换；`update_sleep_theme` 推送 ｜ [→ 20261022_sleep-mode 增轮]
- 真实依赖：真实服务端路由与下载地址推导（pytest）
- 断言：① 清单携带主题包地址且下载路由推导正确（原 UT-75/TP-SV1）② 主题推送工具注册可调用、报文同数字人款（原 UT-76/TP-SV2）③ 推送地址仅 http(s)（原 UT-77/TP-SV3）④ 动态发现/下载/热替换全链（原 UT-11/TP-F40）⑤ 推送热替换不重启（原 UT-13/TP-F44）⑥ 标识边界与纯时钟兜底（原 UT-16/TP-B15）⑦ 服务端既有能力不回归（原 UT-17/TP-SV5）——断言 7 组
- 为什么单元测试抓不到：清单→发现→下载→翻槽→替换的链路跨服务端与设备两仓
- 装配同构声明：下载地址推导锚生产路由，不硬编码基址
- 回填测试类（IP-7 断言 ② 与推送链路，2026-11-03 补齐设备端受理后）：
  - `xiaozhi-esp32-server/tests/test_sleep_theme_push.py`（服务端 pytest：推送工具注册 / url 校验 / 推送报文结构）
  - `xiaozhi-esp32-server/tests/test_sleep_theme_pack.py`（服务端 pytest 3 例新增：下发接口 `GET /xiaozhi/sleep/theme/update/{scene_id}` → 向默认设备下发 `action=update_sleep_theme` + 容器直链；未知场景 / 未登录拒绝）——实测全绿
  - 设备侧受理（`OnXiaozhiThemeMessage` 的 `update_sleep_theme` 分支 → 下载 → 校验 → 解包 → 翻槽 → 热替换）：本轮以**固件构建 EXIT=0 + 契约对拍**承载，真机端到端为条件项（需真机联网与可达服务端）

### IP-8 云端工具入口与定时配置 ｜ P1 ｜ host/服务端
- 链路：云端工具调用 → self.sleep.config 写入 → NVS 持久化 → 定时进入判定 ｜ [→ 20261022_sleep-mode 增轮]
- 真实依赖：真实 MCP 工具注册与 NVS 后端
- 断言：① 云端可调用入口（原 UT-50/TP-F41）② 配置写入即时生效/持久化/非法拒绝（原 UT-51/TP-F42）③ 定时进入三态（到点进入/会话中跳过/与 duration 独立）（原 UT-53/54/55/TP-F47/F48/F49）④ 时刻边界（原 UT-65/TP-B12）⑤ 默认值与持久化边界（原 UT-66/TP-B13）⑥ 未校时不误进（原 UT-67/TP-B14）——断言 6 组
- 为什么单元测试抓不到：工具调用→配置→持久化→定时判定的链路跨 MCP、存储、状态机三单元
- 装配同构声明：工具经生产注册表注册，不测试私注册

### IP-9 端到端主线 ｜ P1 ｜ 端到端（必做，20261108 纠偏）
- 链路：P-1 服务端发起 / P-2 本地发起（无声表盘）/ P-3 命令通道参数序列；真实服务端联调对拍 ｜ [→ 20261021_sleep-mode]
- 真实依赖：真实 QEMU 固件 + 真实服务端全栈 + 移动端真实请求通道（端口纪律 5590–5599）
- 断言：① 服务端发起端到端（原 UT-9/TP-F36）② 本地发起端到端（原 UT-48/TP-F37）③ 命令通道端到端（原 UT-49/TP-F38）④ 真实服务端触发 start/stop 后，设备侧状态序列与**真实上行帧**逐条对拍（原 UT-78/TP-X1）——断言 4 组
- 为什么单元测试抓不到：三主线跨设备、服务端、音频、呈现全链路
- 装配同构声明：全真链路，三端均为生产组件；**环境任一环节缺失即 FAIL，不记 `SKIPPED(env)`、不以 host 单测或契约对拍顶替**（20261108 用户纠偏口径）

### IP-10 主题资源下载落地与呈现热替换 ｜ P1 ｜ host 单测 + QEMU 目标端（真实网络为条件项）
- 链路：睡眠态呈现发现活动槽缺该场景底图 → 后台下载**单文件容器**（地址一律由睡眠下发 URL 权威给出：`self.sleep.start` 随调 `theme_pack_url` 绝对直链 / 服务端主动推送完整直链；设备不再按 OTA 基址拼装 `origin`）→ 容器级校验（§5.1 判据 ①~⑧⑪）+ 条目内容级校验（底图 360×360·4:4:4 / SFXZ 头）→ 解包落 standby 槽（`sleep_<id>.jpg` / `.fxz` / `.scene.json`）→ NVS 翻 `sleep_slot`（SLEEP-CHA-1 键名）→ 到货热替换重绘 ｜ [→ 2026-11-03 重设计（20261103_sleep-theme-package）；2026-11-05 纠正下载基址来源]
- 真实依赖：真实服务端下载路由（设备可达服务端时）；QEMU 板无网络，故下载传输环节为条件项，呈现环节用**服务端真实 4:4:4 资源**落盘后驱动真实解码与送显
- 断言：① 下载地址以下发 URL 为权威（带 `theme_pack_url` 直链时取其直链；无下发直链 / 无清单 → 纯时钟兜底、零 GET）（host，2026-11-05 纠正）② **容器直链**拼装与非法场景标识拒绝（host）③ 备用槽选择与「失败不翻槽」判定（host）④ 容器判据逐条拒绝（magic/版本/total_size/条目越界/条目 CRC/整包 CRC/缺 bg.jpg/条目名非法）（host）⑤ 条目内容级判据：底图严格 360×360、4:4:4 采样通过、4:2:0 拒收；SFXZ 头非法拒收（host）⑥ 资源在位 → 表盘**真实解码并呈现**（QEMU 目标端，对送到面板的真实像素断言：非纯时钟兜底占位色、非纯黑、送显计数 > 0）⑦ **下载地址权威顺序**（2026-11-05 纠正）：推送完整直链 > `self.sleep.start` `theme_pack_url` > 清单 `theme_pack_url`；无下发直链且清单不可达 → 纯时钟兜底、不按 OTA 基址拼装——断言 7 组
- 为什么单元测试抓不到：「下载落盘 → 翻槽 → 表盘按新槽位取资源解码 → 像素上屏」跨网络、存储、表盘三单元，且正确性判据落在**面板真实像素**上
- 装配同构声明：测试输入使用**服务端生产资源本体**（`data/sleep/rain/sleep_rain.jpg`，非合成图），以同时验证设备解码器对生产资源的兼容性；断言锚真实送显像素，不以内部状态位替代
- 回填测试类（IP-10 断言 ①~⑥，2026-11-03 更新）：
  - `test/sleep/test_sleep_theme_download.cc`（host：origin 推导 / **容器直链**拼装 / 备用槽 / JPEG 尺寸 / 4:4:4 采样判定 / SFXZ 头校验）——实测全绿
  - `test/sleep/test_sleep_theme_pack.cc`（host，3 例：容器结构判据逐条 / 条目内容级判据 / 条目提取）——实测全绿
  - `test/sleep/test_sleep_theme_download.cc`（host，增 2 例：清单地址拼装 / 地址权威顺序）——实测全绿
  - `main/test/test_sleep_dial_qemu.cc::sleep_dial_scene_asset_present_renders_background_ac9`（QEMU 目标端真实显示通路，随 `test/boot/run_dh_render_ut.sh` 运行）——实测 PASS
  - 条件项（本期未执行）：设备 ↔ 真实服务端网络下载全链路（需真机或可达服务端的宿主）；升级条件：真机联网可用时执行，观测下载任务日志、翻槽后 `sleep_slot`（SLEEP-CHA-1 键名）变化与热替换重绘

### IP-11 主题包容器跨端一致性 ｜ P1 ｜ 服务端 pytest + 设备端 host 单测
- 链路：服务端托管散件（底图 / 动画 / 场景定义）→ 打包工具 `pack_sleep_theme.py` → `.sltp` 容器 → 设备端 `SleepThemePack::Parse` + 条目内容级校验 → 解包落槽 → 场景定义解析为引擎场景 ｜ [→ 2026-11-03 新增（20261103_sleep-theme-package）]
- 真实依赖：**服务端真实产物字节**（`data/sleep/<id>/sleep_<id>.sltp`，非合成容器）+ 设备端生产解析器
- 断言：① 六主题容器字节符合 `SLTP` v1 布局（**测试侧独立解析**：magic/version/count/total_size/索引/条目 CRC/整包 CRC）（服务端 pytest）② 必需条目 `bg.jpg` 齐备且为 360×360 baseline 4:4:4；`fx.fxz` 为 SFXZ（服务端 pytest）③ 清单每项带 `pack` 且容器文件真实存在；清单 `theme_pack_url` 为容器直链（服务端 pytest）④ 下载路由响应体即容器字节（服务端 pytest）⑤ 打包工具对缺失底图 / 非 4:4:4 底图显式报错退出非零、不产出残包（服务端 pytest）⑥ 设备端解析器对服务端产物给出相同结论（结构判据 + 条目内容级判据）（设备端 host 单测 + 跨端同字节比对）⑦ 包内 `scene.json` 被解析为引擎可消费场景（type/rect/p 缺项补零/stars/keys 装配正确；非法定义判失败并可回落）（设备端 host 单测）——断言 7 组
- 为什么单元测试抓不到：**打包端与解析端分属两个子工程**，判据漂移（两端各写一套）只有跨端同字节比对才暴露
- 装配同构声明：服务端 pytest 使用**独立实现的容器解析器**（不复用打包工具代码），避免自证；设备端 host 单测使用生产解析器源码
- 回填测试类（IP-11 断言 ①~⑦，2026-11-03）：
  - `xiaozhi-esp32-server/tests/test_sleep_theme_pack.py`（服务端 pytest，12 例：六主题容器布局 / 清单 pack 与文件存在 / 清单直链 / 下载路由直出 / 打包工具可复现 / 缺底图报错 / 非 4:4:4 报错）——实测全绿
  - `xiaozhi-esp32-embedded2/test/sleep/test_sleep_theme_pack.cc`（设备端 host，3 例：结构判据逐条 / 条目内容级判据 / 条目提取）——实测全绿
  - `xiaozhi-esp32-embedded2/test/sleep/test_sleep_scene_def.cc`（设备端 host，3 例：场景定义装配正确 / 非法输入拒绝 / 释放幂等）——实测全绿
  - 条件项（本期未执行）：真机/可达服务端环境下的**真实网络下发全链路**（设备下载容器 → 落槽 → 翻槽 → 表盘呈现）——需真机联网或可达服务端的宿主；升级条件：真机联网可用时执行，观测下载日志与翻槽后 `sleep_slot`（SLEEP-CHA-1 键名）变化

### IP-14 用户暂停意图端到端同步 ｜ P1 ｜ 服务端 IT + QEMU 固件运行观测
- 链路：移动端 `{playing:false|true}` → 服务端 `_pause`/`_resume` 下发 `self.sleep.pause`/`self.sleep.resume` → 设备用户暂停态位与 `SleepAudioSink` duck/unduck、表盘停帧/复帧 → `notifications/sleep-state-changed` 上报 → 服务端泵联动与 `playing` 帧回填 → 移动端分区写入 ｜ [→ 20261127_sync-sleep-pause]
- 真实依赖：真实 aiohttp 路由与鉴权、真实 MCPClient + `call_mcp_tool` + `handle_mcp_message` 回包链、真实 `SleepMusicPump`、QEMU 固件中真实 `SleepApp` 与呈现层交还事件（不用 sim/假 conn/预置应答）。
- 断言：① 暂停链路下发顺序为「设备 pause 应答 → 泵 pause → 推帧」，最终 `conn.sleep_state.reason == "pause"`；② 设备上报 `paused/pause` 且 QEMU 帧计数在暂停期间不增长、音频管线 duck；③ 暂停期间注入数字人交还完成事件与表情推送，设备不上报 `playing`、不解 duck、表盘仍停帧；④ 服务端在用户暂停态期间收到迟到的 `playing/resume` 上报不触发泵续播、不覆盖暂停态；⑤ 恢复链路下发顺序对称、泵续播与计时重建完成、设备上报 `playing/resume`；⑥ 重复 pause/resume 请求幂等（不重复上报/起播）；⑦ 旧设备桩（无 pause/resume 工具）下服务端点仍返回成功且仅停泵；⑧ 设备重启后不保持用户暂停态。
- 为什么单元测试抓不到：缺陷发生在「服务端下发时序 → 设备状态位 → 呈现层自动恢复入口 → 上报回灌服务端泵」闭环，单侧单测无法观察跨端状态覆盖与迟到上报造成的播放复活。
- 装配同构声明：测试装配须为真实服务端连接对象 + 真实 MCP 回包链 + QEMU 固件真实交还事件源；不得以桩设备直接调用 `SleepApp::Resume` 代替交还事件链，不得跳过 app WS 推帧断言（防假绿）。
- 回填测试类：`xiaozhi-esp32-server/tests/it/test_sleep_pause_sync_it.py::TestSleepPauseSyncIT`（4 条用例：下发顺序与用户态写入 / 自动恢复上报门禁 / 恢复时序 / 幂等与旧设备降级；实跑 4 passed）。设备侧 QEMU 运行观测未纳入自动化测试，转 ④ 代码审核人工复核（TC-CHA-03）。

## 本期不做与执行策略

| 不做的场景 | 原因 | 什么条件下做（升级条件） |
| --- | --- | --- |
| IT-1 虚拟板帧统计段 / IT-6 手势（IT-9 端到端已于 20261108 升为必做） | 环境条件项：需 QEMU 实例与服务端可达（用户实例独占 5555/5557；AI 自验用 5590–5599） | 环境可用时按 `./quickstart.md` 补跑；不满足记 `SKIPPED(env)`，不判 FAIL、不得以 host 单测顶替 |
| 真机音频试听（原 TP-X3：MOE-CAT XD 实物音乐出声/音量/避让） | 无实物记条件项（原豁免表） | 实物到位后按 `./quickstart.md` 补跑 |
| 资产镜像容量对拍（原 TP-X2：睡眠资源入 assets 后不超容、烧录偏移正确） | 条件项：依赖分区调整落地 | 分区调整落地后按 `./quickstart.md` 对拍 |
| 服务端未重泵音乐轨保持 | 已知限制不判失败（20261022 增轮 CHK-11 答复口径，原 UT-12/TP-F43 如实登记） | 服务端配合改泵后按新判据补验 |
| IP-11 iOS / Android 真机实跑 | WSL 环境限制（L3 iOS 记 SKIPPED(env)） | ⑥ UAT；Web 冒烟按 `quickstart.md` §7 P-M1 |
| 其余四个睡眠场景（用户 CHK-3「砍掉」） | 清单只登记两个各有真实 `manifest.json` 的场景，其余不登记、不验证 | 真实资源到位后按 IT-12 参数化补跑 |
| 移动端睡觉页用例 | 设计份 `./xiaozhi-esp32-mobile-ui.md` 已承载设计；用例随移动端实现立项另补 | 移动端实现立项后按新 AC 落判据 |

## 旧 TP/UT → 新落点映射

| 旧 | 新落点 |
| --- | --- |
| TP-F1 → UT-18、TP-F4 → UT-19、TP-F5 → UT-20、TP-F7 → UT-21、TP-F8 → UT-22、TP-F2 → UT-1、TP-F3 → UT-2、TP-P1 → UT-68、TP-P2 → UT-69 | IP-1（IT-1；TP-F2/F3/P1/P2 host 单测段归 AC 派生单元测试 + 虚拟板统计条件项） |
| TP-SV4 → UT-6、TP-B8 → UT-15、TP-F45 → UT-52、TP-F10 → UT-23、TP-F11 → UT-24、TP-F12 → UT-25、TP-P3 → UT-70、TP-F46 → UT-14 | IP-2（IT-2） |
| TP-F14 → UT-27、TP-F15 → UT-28、TP-F16 → UT-29、TP-B4 → UT-58、TP-B5 → UT-59、TP-B6 → UT-60、TP-B7 → UT-61、TP-S1 → UT-72、TP-B11 → UT-64、TP-P4 → UT-71 | IP-3（IT-3） |
| TP-F23 → UT-36、TP-F24 → UT-37、TP-F25 → UT-38、TP-F26 → UT-39、TP-F27 → UT-40、TP-F28 → UT-41、TP-F29 → UT-42、TP-F30 → UT-43、TP-B1 → UT-56、TP-B2 → UT-57、TP-S2 → UT-73 | IP-4（IT-4） |
| TP-F17 → UT-30、TP-F18 → UT-31、TP-F19 → UT-32、TP-F20 → UT-33、TP-B10 → UT-63、TP-F21 → UT-34、TP-F22 → UT-35、TP-S3 → UT-74、TP-B9 → UT-62 | IP-5（IT-5） |
| TP-F31 → UT-44、TP-F32 → UT-45、TP-F33 → UT-46、TP-F34 → UT-47、TP-F35 → UT-4 | IP-6（IT-6，条件项） |
| TP-SV1 → UT-75、TP-SV2 → UT-76、TP-SV3 → UT-77、TP-F40 → UT-11、TP-F44 → UT-13、TP-B15 → UT-16、TP-SV5 → UT-17 | IP-7（IT-7） |
| TP-F41 → UT-50、TP-F42 → UT-51、TP-F47 → UT-53、TP-F48 → UT-54、TP-F49 → UT-55、TP-B12 → UT-65、TP-B13 → UT-66、TP-B14 → UT-67 | IP-8（IT-8） |
| TP-F36 → UT-9、TP-F37 → UT-48、TP-F38 → UT-49、TP-X1 → UT-78 | IP-9（IT-9，条件项） |
| 2026-11-01 新增：AC-9/AC-11 派生单元测试——下载基址推导 / 资源地址拼装 / 备用槽选择 / JPEG 尺寸与 4:4:4 采样判定 / SFXZ 头校验（host，6 例）；资源在位 → 背景图真实解码并呈现（QEMU 目标端像素断言） | IP-10（IT-10） |
| 2026-11-03 新增（20261103_sleep-theme-package）：AC-12/AC-13 派生单元测试——`SLTP` 容器结构判据逐条拒绝 / 条目内容级判据（底图 360×360·4:4:4、SFXZ 头）/ 条目提取（host，3 例）；包内场景定义装配与非法拒绝（host，3 例）；服务端容器产物独立解析校验 + 清单直链 + 下载路由直出 + 打包工具报错路径（server pytest，12 例） | IP-10（IT-10）、IP-11（IT-11） |
| TP-F6 → UT-3、TP-B3 → UT-5、TP-F13 → UT-26、TP-F43 → UT-12 | TP-F6/B3/F13：AC-6/AC-1 派生单元测试（host 单测/静态断言）；TP-F43：本期不做（已知限制，见「本期不做」） |
| TP-X2 → UT-79、TP-X3 → UT-7 | 本期不做（条件项，见「本期不做」） |

> 承接版缺口说明（原覆盖对账表）：UT 清单中标注「待回填/待细化」的项按新规范归 AC 派生单元测试承载；下次触碰 ③ SPEC 节点时按设计份细化判据并核到 0。

### IP-12 移动端 ↔ 服务端 ↔ QEMU 设备端 三端真实链路 ｜ P1 ｜ 真实进程 E2E（必做）

- 链路：移动端真实 JWT + `fetch` 发语义请求 → 服务端五端点真实受理（统一响应体）→ `_resolve_default_device` 解析真实在线设备 → 经设备 WS 下发 MCP `self.sleep.start` / `stop` → QEMU 真实固件受理、进入/退出睡眠态并上行 `sleep-state-changed` → 服务端经 app WS 推 `sleep` 帧 → 移动端 `sleep` 分区按帧回填 ｜ [→ 20261108_sleep-real-e2e]
- 真实依赖：**由测试进程自行拉起 / 停止**三端真实进程并同窗取证——自启服务端全栈（**18200** 设备 WS / **18203** HTTP，宿主 8000/8003/8103 均为使用者既有实例，实测不可劫持）、QEMU 真实固件镜像（REPL **5597**，落在 5590–5599 段且不占 5555/5557）、移动端真实请求通道；端口任一被占即 FAIL，不重试、不换端点绕过。`XIAOZHI_DATABASE_URL` 指向独立 `data/it_evidence/it_sleep.db` 且不污染既有 `xiaozhi.db`；固件在 fixture 内临时把板级 `sdkconfig_qemu` 的 OTA 端口改为 `10.0.2.2:18203` 后 `idf.py -B build-it build` 重编，构建完逐字恢复；运行期 `data/.config.yaml` 追加 `app_ws.activity_timeout=300` 并由真实客户端每 10s 发 `{"t":"ping"}` 保活，teardown 逐字恢复。默认设备绑定记录经既有接口写入、测试账号 JWT 运行期取得；清单只登记两个各有真实 `manifest.json` 的场景；设备侧清单与下载携带真实登录态、不加鉴权白名单。**禁止** sim 通道、假 conn、预置应答、契约对拍、伪造上行帧。
- 断言：① 真实 HTTP 响应为 `ok=true` 统一响应体并留真实请求地址 / 状态码 / 响应字节 ② 服务端真实下发 `self.sleep.start`（含容器直链）且 QEMU 上行 `playing/start` ③ 设备真实睡眠态迁移与呈现 / 送显证据 ④ 停止链路 `self.sleep.stop` → 上行 `stopped/manual` → 服务端状态与移动端回填一致 ⑤ app WS 真实 `sleep` 帧被移动端接收并增量回填 ⑥ 设备离线 / 未绑定真实返回 `DEVICE_OFFLINE` / `NO_DEFAULT_DEVICE` 且设备状态不变 ⑦ 无 JWT 真实 401 且零设备下发 ⑧ 三端进程证据时间戳同窗、任一缺失即 FAIL ⑨ 起播随调下发主题包直链（真实形状 `{playing}` 起播、pack≡scene 见 F-9/AC-13）、播放中改主题自动重新下发、未播放改主题不自动下发 ⑩ 服务端计时到点真实下发 `self.sleep.stop`、设备与移动端不自行计时 ⑪ 两个各有真实 `manifest.json` 的场景各跑一次起播→进入→停止，其余四场景未登记 ⑫ 设备侧清单 / 下载经 OTA 下发的真实登录态携带 Bearer 头、中间件未加白名单、未登录真实未授权且零设备下发——断言 12 组（对齐 F-9/AC-1~12）
- 为什么单元测试抓不到：链路跨三个独立进程与两套 WebSocket（设备 WS / app WS）、业务库绑定关系与真实固件状态机；单进程单测或 sim 装配无法暴露「端点不存在 / 响应体不兼容 / 设备地址不可达 / 绑定缺失 / 推送帧未产出」这类只在真实装配下显形的断点，正是本轮用户纠偏所指。
- 装配同构声明：与生产完全同构——同一服务端进程、同一鉴权中间件、同一 `sleep_handler` 下发路径、同一 QEMU 板固件与 OTA 取址、同一移动端统一请求封装；仅测试账号与地址由运行期环境变量注入，不替换任何生产组件。单测可用 `sim`，**集成测试必须串通全链路、用真实数据**（用户 CHK-2）。测试进程负责起停环境，环境不满足即 FAIL、不记 `SKIPPED`、不以 host 单测或构建成功顶替。
- 回填测试类（③ IMPLEMENT 已落地，2026-11-08 实跑）：`xiaozhi-esp32-server/tests/it/test_sleep_real_three_end.py::TestSleepRealThreeEndIT`（12 个 `test_01`~`test_12` 方法逐条对应本节 ①~⑫ 断言，按定义顺序共享同一套真实三端进程）；`xiaozhi-esp32-server/tests/it/conftest.py::real_env` 为独立起停 fixture（同名子目录 fixture 覆盖根级 autouse 桩，零 sim / 零假 conn）。判据命令唯一落点 `./quickstart.md` §8.3。
  - 实测结论：`/home/leiyf/.conda/envs/esp/bin/python -m pytest tests/it/test_sleep_real_three_end.py -v` → **12 passed in 122.93s**（2026-11-08）；**2026-11-12 复跑（请求形状订正为移动端真实形状 `{playing}` + conftest bind/set-default 断言对齐统一响应体 `{ok,data}`[20261110 轮登记的基线漂移在此修复] + test_10 读帧改为窗口内等待 playing=false[设备回执可被主题下载长任务排队后至]）→ `12 passed in 121.70s`**；本轮起播/切换全链（⑨ pack≡scene、⑪ 两场景经 /noise 映射 + 真实形状起播）在真服务端 + QEMU 真固件下验证。
  - 证据：`data/it_evidence/http_calls.jsonl`（真实响应字节）、`server_stdout.log`（真实下发 `self.sleep.start/stop`）、`qemu_uart0.log`（真实固件上行 `sleep-state-changed` 与状态机迁移）、`app_ws_frames.jsonl`（`s=11` 定时设置 → 72s 后 `s=13` 真实到点停播）、`process_timestamps.json`（三端进程同窗）、`firmware_build.log`、`qemu_stderr.log`。

### IP-13 播放态控制四链路 ｜ P1 ｜ 服务端 pytest + 移动端 jest（设备侧真实链路为条件项）｜ [← 20261110_sleep-playback-controls]

- 链路：移动端播放/暂停/恢复/白噪切换/终止 → 服务端五端点 → 泵 `pause/resume`/换泵、计时取消/重建、MCP `self.sleep.start/stop` → 设备端呈现 → app WS `sleep` 帧回填移动端分区。
- 真实依赖：真实 `SleepAppHandler` + 真实 `SleepMusicPump`；移动端真 `SleepScreen` + 真 `comm/request` + sim fixture（仅固定服务端响应）。设备侧真实三端链路沿用 IT-12 fixture 条件项，不满足记 `SKIPPED(env)` 且不并入 IT-13 结论；**禁止**用 sim 顶替 IT-12。
- 断言（IT-13，8 组）：① 暂停调用 `pump.pause()`、取消计时、推帧不含 `remain`、设备未收到 `self.sleep.stop`（F-8/AC-23）；② 恢复调用 `pump.resume()`、按剩余重建计时、不重发 start、音乐流位置连续（AC-24）；③ 播放态改白噪重发 `self.sleep.start` 且场景为新真实场景、旧泵已停（AC-25）；④ 终止下发 `self.sleep.stop` 且推 `remain=档位总秒数`（AC-26）；⑤ 请求失败时移动端分区快照回滚且出现 `sleep.error.requestFailed` 文本（AC-27）；⑥ 暂停期间改主题/定时档与重复恢复不破坏状态机（幂等，边界穷尽）；⑦ 起播（真实形状 `{playing}`）场景取「显式 noise → 最近选择 → 默认 rain」且 `theme_pack_url` 恒与 manifest 同场景 id（F-9/AC-13：先白噪后起播、无选择起播、显式 noise 起播、播放中切主题后停止再起播四分支）（`20261112_sleep-switch-effective`）；⑧ 请求形状对齐真实移动端——起播调用不得携带 App 不发送的 `noise` 字段（除显式分支单列用例）（`20261112_sleep-switch-effective`，FB-20261112-sleep-it-request-shape）。
- 为什么单元测试抓不到：泵生命周期、计时任务、MCP 下发与 app WS 推帧分属不同单元，只有跨端串跑才能暴露「暂停被当停止」「白噪只映射不下发」「失败伪装成功」。
- 装配同构声明：服务端真实 handler/泵、移动端真屏 + 统一请求封装；替身只固定契约边界。
- 回填测试类（③ IMPLEMENT 已落地，2026-11-11 实跑；**2026-11-12 形状订正后复跑全绿**）：`xiaozhi-esp32-server/tests/test_sleep_playback_controls_it.py::TestSleepPlaybackControlsIT`（6 个 `test_IT_13_1`~`test_IT_13_7` 方法对应断言①②③④⑥⑦，真 handler + 真 `SleepMusicPump`（真 ffmpeg 进程），替身只固定 MCP/WS 设备边界；起播调用已改移动端真实形状 `{playing}`，`test_IT_13_7` 为断言⑦四分支）+ `xiaozhi-esp32-mobile/__tests__/it/SleepPlaybackControlsIT.test.tsx`（3 用例对应断言⑤与 §6.3 界面口径：失败回滚 + 提示、成功清除、离线优先）。单元测试按 F-8/AC-23~27/AC-28 派生、名带 AC 号/需求号：server `tests/test_sleep_playback_controls.py`（23 用例，含 20261112 四分支）+ mobile `__tests__/sleep/state.test.ts`（13 用例，含 AC-28 映射表全量）；设备侧真实三端链路归 IT-12 条件项，不并入 IT-13 结论。**2026-11-12 实跑：`pytest tests/test_sleep_playback_controls_it.py` → 6 passed**。

## 20261110 变更与增量日志

- 新增 IP-13 / IT-13（播放态控制四链路，owner `20261110_sleep-playback-controls`）；矩阵缺口维持 0。测试类已回填并实跑：server `TestSleepPlaybackControlsIT` 5 PASS + mobile `SleepPlaybackControlsIT` 3 PASS（2026-11-11）；单元测试 server 16 + mobile 3 名带 AC-23~27 号全绿。受影响 AC：F-8/AC-11、AC-14、AC-17 口径修正 + 新增 AC-23~27。

## 20261108 变更与增量日志

- IP-9 由条件项升为必做（去掉「服务端不可达记 SKIPPED 不判 FAIL」）；新增 IP-12 / IT-12（三端真实链路，8 组断言）；「本期不做」表移除已补齐的缺口①、移除 IT-9 条件项、新增其余场景条件项；集成点矩阵缺口仍为 0。
- 2026-11-08（`20261108_sleep-offline-hint` 评估）：离线提示（F-8/AC-22）为同进程 `device` 分区读 + 渲染判定，**无新增跨单元集成点**，矩阵缺口仍为 0；IT-11 界面装配回归增离线提示断言（离线态渲染 / 未知态不渲染），真实 `DEVICE_OFFLINE` 失败码分支仍归 IT-12 断言⑥（F-9/AC-6 同向口径已记 spec.md）。

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| TC-CHA-01 | done | 设计→需求 | IP-9 / IP-12 / IT-12 / 本期不做表 / F-9 AC-8 | 用户纠偏：集成测试不得以模拟数据或 SKIPPED 冒充真实三端链路结论 | spec.md F-9、验收原则、F-8 验收手段 |

## 20261109 变更与增量日志

- 2026-11-09（`20261109_sleep-offline-play-guard` 评估）：离线起播封锁（F-8/AC-22 改写口径）为同进程 `device` 分区读 + 渲染/请求判定，**无新增跨单元集成点**，矩阵缺口仍为 0；IT-11 界面装配回归断言扩展为：① 离线态渲染提示 + 播放/暂停/停止钮禁用灰化且点击零语义请求 ② 离线发生时播放态自动转停止 ③ 离线时白噪音点击仅切选中噪音（不置播放态、不发请求）④ 未知态提示不渲染且交互照旧（回归锚点）；真实 `DEVICE_OFFLINE` 失败码分支仍归 IT-12 断言⑥（F-9/AC-6 同向口径已同步 spec.md）。

## 2026-11-17 变更与增量日志（`20261117_sleep-converge-real`）

- 2026-11-17（档位收敛与去子屏评估）：主题四档→两档、白噪音六档→两档（档位 id 直接用真实场景 `rain`/`fireplace`、无映射）、删「屏幕主题」入口与 `SleepTheme` 子屏均为**同进程渲染 + 请求 + 分区回填判定**（UI 档位 id=请求体值=回填值），**无新增跨单元集成点**，矩阵缺口仍为 0；server / embedded2 零改动，IP-11（主题包容器跨端一致性）与 IT-12/IT-13 三端链路零变更。IT-11 界面装配回归断言随档位收敛调整：① 主题卡渲染恰 `rain`/`fireplace` 两档（无 star/moon/minimal/breath）、白噪音卡恰两档（无 wave/forest/cafe/purr）② 点击主题/白噪音档发出的请求体值 = 该档 id（无映射）③ 注入 `noise`/`theme`=`rain|fireplace` 回填帧后选中态保持、不跳回 ④ 渲染树与导航表无「屏幕主题」入口/`SleepTheme` 屏。单元测试从 F-8/AC-7~12、AC-28 收敛口径派生（测名带 AC 号）。
- 增量日志：

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| TC-CHA-02 | done | 设计→需求 | IT-11 界面装配回归断言 / F-8 AC-7~12、AC-28 | 档位数收敛与去子屏改变界面回归口径，但无新增跨单元耦合点 | spec.md F-8 能力表 ③④、AC-7~12、AC-28、F-CHA-10；mobile-ui.md UI-CHA-12 |


- 2026-12-02（`20261202_sleep-ui-merge-scene`）：IT-11 断言随两卡合并改写——① 场景卡六档渲染 + `sleep-theme-opt-*` 渲染树命中 0 + 「睡眠主题」文案命中 0 ② 点场景档恰一次 `/noise` 请求（无 `/theme` 请求）③ 回填帧 `noise`/`theme` 同名不跳回（双字段同步同写）④⑤ 渲染树/注册表无主题卡与 `SleepTheme` 屏（注册表行数断言口径不变，28→29 为 master 既存欠账非本需求）；无新增跨单元集成点，IP-11/IP-12/IT-12/IT-13 链路口径零变更；单元测试从 F-8/AC-7~12、AC-28 合并口径派生（测名带 AC 号）。
- 2026-12-02（`20261202_sleep-six-scenes`）：档位两档→六档（真实场景 id 集合 `rain/fireplace/cafe/forest/ocean/purr`，无映射不变），无新增跨单元集成点、IP-11/IP-12/IT-12/IT-13 链路口径零变更；IT-11 界面装配断言随扩档调整：① 主题卡/白噪音卡渲染六档 ② 点击请求体值 = 该档 id ③ 回填帧 `noise`/`theme` 仍同名不跳回 ④ 渲染树与导航表无「屏幕主题」入口/`SleepTheme` 屏（注册表行数断言口径不变）；单元测试从 F-8/AC-7~12、AC-28 六档口径派生（测名带 AC 号）。
- 2026-11-17 ③ IMPLEMENT 回填（`20261117_sleep-converge-real`）：IT-11 六组断言随档位收敛落地实跑——`__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx`（①两档渲染+初始 60/rain/rain ②主题/噪音请求体直发 `fireplace`/`fireplace` + 播放条「壁炉」联动 ③④⑥ 口径零变更全过 ⑤ 渲染树/注册表无屏幕主题入口与 `SleepTheme` 子屏、注册表恰 28 行）+ `MoeCatSleepOfflineHintIT`（离线点噪音 fireplace 档）/ `MoeCatSleepRealChannelIT`（合法集==真实场景集、直发、回填不归一）全过。全量对账：`pnpm test` 失败集合与基线 `21d8915b` 完全一致（18 条，均为 device/me 域主干在途欠账，本轮零新增）；`npx tsc --noEmit` 23 条==基线集合；eslint 触及路径零告警。`TC-CHA-02` 状态置 `done`。

## 2026-11-08 答复回写补充（设计出口卡点闭环）

- 按用户 13 条答复回写：IP-12 矩阵行与小节新增主题三态 / 服务端定时 / 两真实场景 / 设备登录态 / 测试进程自启动环境，断言由 8 组扩为 12 组（对齐 F-9/AC-9~12）；「本期不做」表其余场景改为「砍掉、不登记」；DEC-3 按推荐、DEC-6 按改判定稿。集成点矩阵缺口仍为 0，契约冻结。

## 2026-11-08 ③ IMPLEMENT 回填（实测口径）

- IT-12 已落地为 `TestSleepRealThreeEndIT` 并实跑 **12 passed**；IP-12 的端口/独立 DB/固件运行期重编/app WS 保活按实测回改，判据命令与实际一致（`./quickstart.md` §8）。`TC-CHA-01` 状态置 `done`。
- 端口由 8000/8003 改为 18200/18203 属宿主既有实例占用的环境事实，不改变任何冻结契约；按 constitution I-4.6 判据（一次性环境/工具故障）不登记 feedback 候选，归因留在本节。
- 阶段 C 另发现既有 sleep 服务端测试 5 例仍按六场景断言（`contradicts`，P1），已补 T-88 回阶段 B 同步，不以放宽断言方式凑绿。

## 20261110_sleep-playback-controls 变更与增量日志

- 新增 IP-13 / IT-13（播放态控制四链路）；矩阵缺口维持 0。受影响 AC：F-8/AC-11、AC-14、AC-17 口径修正 + 新增 AC-23~27；对端 `spec.md` / `design.md` / `mobile-ui.md` / `server-api.md` / `data-model.md` / `tasks.md` 同步增量。
- 状态：设计冻结待用户确认，③ IMPLEMENT 后回填测试类与实跑证据；本轮不写实现码/测试码（用户「确认后再进入实现」）。

## 20261112_sleep-switch-effective 变更与增量日志

- IP-13 断言 6 组 → 8 组（新增 ⑦ 起播场景来源与 pack≡scene 四分支、⑧ 请求形状对齐真实移动端）；IP-12 断言 ⑨ 补真实形状与 pack≡scene 口径；矩阵缺口维持 0。IT-12 / IT-13 起播调用形状订正为 `{playing}`（App 真实形状），显式 `noise` 分支单列用例；测试类回填与复跑证据见回填行。受影响 AC：F-9/AC-13（新增）、F-8/AC-28（新增）。
- 规范漏洞（请求形状未对齐真实客户端）已登记 `specs/feedback/20261112-sleep-it-request-shape.md`（FB-20261112-sleep-it-request-shape，待挑选）。
