# quickstart.md — wake 端到端验证指南（现状）

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 各 AC/UT 的执行命令与环境纪律的**单一归宿**（`./spec.md` 与 `./integration-test.md` 只留指针、不复制命令）。所有命令在工程根执行；固件目录 `xiaozhi-esp32-embedded2/`；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。
> **纪律**：AI 自行启动虚拟板一律只用 **5590–5599** 段（用户实例固定占用 5555/5557）；本组件历史上全部运行项均由**用户侧实例**复测，AI 不自启、不伪造 PASS。
> **符号真源**：命令中出现的文件名、关键词表、日志字面均以 `xiaozhi-esp32-embedded2-api.md` / `data-model.md` §5 为准；改名须先更新真源再改本文件。

## 1. 构建主闸（AC-17 / UT-1，历史留档 · 本迁移轮未重跑）

```bash
cd xiaozhi-esp32-embedded2 && idf.py build                      # 默认虚拟板，期望退出码 0 + build/embedded2.bin
idf.py set-target esp32s3 && rm -f sdkconfig && idf.py build     # 切板须重建 sdkconfig（已知问题：已有 build/+sdkconfig 时仅设环境变量不切板）
XIAOZHI_BOARD=waveshare_amoled_175c idf.py build                 # 1.75C 真机板（AC-4/AC-17）
```

历史结果（照旧留档，不改写、不虚构新值）：V1 虚拟板 2026-09-23 退出码 0、`embedded2.bin` 0xf7100（app 分区余 3%）；V2 严格切板 2026-09-23 退出码 0、app 分区 0x3f0000；后续各轮 V1 复跑 0xfd620（收编）/ 0xfcfb0（直调）/ 0x130a20（共用视图，app 分区余 70%）；2026-09-26、2026-09-28 两轮 V2 **未重跑**（增量仅板无关代码，切板重建会破坏用户工作流），沿用首轮记录。

## 2. 分层与换板静态判据（AC-1 / AC-4 / AC-27 / TP-2 / TP-17）

```bash
cd xiaozhi-esp32-embedded2
# AC-1：物理层三文件零业务语义（须为空；关键词表真源见 api §1）
grep -nE "MainState|kAppEventBase|Protocol|SetEmote|esp_timer" \
  components/framework/device/wake.h \
  components/board_qemu/qemu_wake.cc \
  components/board_waveshare_amoled_175c/waveshare_wake.cc
# AC-4（20261020_wake 修正口径）：唤醒链路的状态判定与呈现实现零板型符号（须为空）
grep -nE "board_qemu|waveshare|BOARD_|QEMU" main/state/app_state_machine.cc main/emote/emote_view.cc
# AC-4 允许面核对：main/ 全域命中处须逐处归属审查（预期仅 REPL 扩展装配面 + 注释）
grep -rlE "board_qemu|waveshare|BOARD_|XIAOZHI_BOARD" main/
# AC-27：第三类板不提供唤醒设备（须为空 ⇒ GetWake() 落基类空指针 ⇒ 应用层零分支即降级）
ls components/board_moe/ | grep -i wake; grep -rn "GetWake" components/board_moe/
```

- 判定口径：0 命中即该项 PASS；命中处须核对是否属 `api.md` §4 偏差④登记的"控制台命令扩展装配面"允许面——允许面外的板型判定即 AC-4 FAIL。

## 3. 入口收敛 / 方向判定 / 零直接装配（AC-5 / AC-12 / AC-14 / AC-23 / AC-24 / TP-7 / TP-8 / TP-9）

```bash
cd xiaozhi-esp32-embedded2
# AC-5：两来源同一收敛入口（预期各 1 处调用 + 1 处定义）
grep -n "EmitWakeRequest" main/application.cc
# AC-5/AC-24：唤醒入口体内与会话启动解耦（**预期：命中的 2 行全是注释**（`:32` 标记说明、`:219` 分支说明，属 tasks V4 待清理的过期注释），**代码调用 0 处**；`EmitWakeRequest` 体内（`:312-319`）只允许日志 + 唤醒词登记）
grep -n "StartChat" main/application.cc
grep -n "StartChat" <(sed -n '312,319p' main/application.cc)   # 收敛入口函数体内须为空
# AC-5：冗余归一应用事件与呈现指令事件已删（两条均须为空，注释命中不计）
grep -rn "kWakeRequested\|WakeRequest" main/ | grep -v "EmitWakeRequest"
grep -rnE "kEmoteChanged|EmoteChange" main/
# AC-23：唤醒词透传链（登记 → 生命周期入参 → 上报）
grep -n "SetPendingWakeWord\|pending_wake_word_" main/application.cc main/xiaozhi/include/xiaozhi_app.h main/xiaozhi/xiaozhi_app.cc
# AC-24：会话启动只发生在生命周期入口
grep -n "StartChat(pending_wake_word_)" main/xiaozhi/xiaozhi_app.cc
# AC-12/AC-14：方向判定三分支（非运行态返回当前态；熄屏/睡眠 ⇒ 待机；运行态 ⇒ 绑定前置后会话态）
sed -n '24,40p' main/state/app_state_machine.cc
grep -n "WakeTargetState" main/state/app_state_machine.cc      # 预期：定义 1 + 两来源各 1 处调用
```

## 4. 反馈互斥 / 上报唯一 / 离线与回退（AC-7 / AC-9 / AC-10 / AC-11 / AC-20 / AC-26 / TP-10 / TP-12 / TP-13 / TP-19）

```bash
cd xiaozhi-esp32-embedded2
# AC-7：唤醒词上报业务调用点唯一（协议层实现与其无调用者的透传包装除外）
grep -rn "SendWakeWordDetected" main/
# AC-8/AC-10/AC-11/AC-19/AC-21：表现端口日志字面锚点（与 data-model §5 逐字对齐）
grep -nE '"ack"|"prompt=%s"|"emote=%s"|"send wake word detected' main/xiaozhi/xiaozhi_app.cc
# AC-9：本地反馈与离线反馈互斥、上报仅就绪分支（走查 StartChat 三分支）
sed -n '334,424p' main/xiaozhi/xiaozhi_app.cc
# AC-10/AC-26：30s 表情回退定时器与释放语义
grep -n "kRevertDelayUs\|StartRevertTimer\|CancelRevertTimer\|ReleaseEmote" main/xiaozhi/xiaozhi_app.cc main/emote/emote_view.cc
# AC-26/UT-13：失败事件出口无生产者（预期：仅头文件声明 + 定义 + 状态机分支 + 注释，零投递调用）
grep -rn "PostWakeFailed" main/ ; grep -rn "kWakeFailed" main/
# AC-15/AC-26：静默超时 ⇒ 停会话 ⇒ 投超时事件 ⇒ 状态回待机
grep -n "IdleTimerCb\|kXiaozhiIdleTimeout\|GetVoiceTimeoutMs" main/xiaozhi/xiaozhi_app.cc main/state/app_state_machine.cc
```

## 5. 呈现互斥与单一视图（AC-21 / AC-22 / TP-6 / TP-15 / TP-16）

```bash
cd xiaozhi-esp32-embedded2
# AC-22②：待机应用不识别表情名、不订阅应用域事件（两条均须为空）
grep -rnE '"crying"|"neutral"|"smile"' main/clock/
grep -n "kAppEventBase" main/clock/clock_app.cc
# AC-22③：共用视图不经总线（须为空）
grep -nE "EventBus|Subscribe|Post" main/emote/emote_view.cc main/emote/include/emote_view.h
# AC-22④：绘制入口含表情持有与数字人接管两道抑制
sed -n '33,90p' main/emote/emote_view.cc
# AC-21：转发链与释放语义锚点
grep -n "PushServerEmotion\|HumanTakeover" main/emote/emote_view.cc main/include/application.h
# 旧锚点须为 0 命中（偏差③/⑤登记：现码不存在，勿再据此判定）
grep -rnE "EXPRESSION ENTER|frame pushed|\[emote\] draw|EmoteId|SetEmote\(" main/ components/ | grep -v "^.*://"
```

## 6. 虚拟板运行验证（全部为**条件项**：AC-2/6/7/8/10~15/19/20/21/25 / TP-3/4/5/6/21/22）

**前置**：空闲虚拟板实例（AI 只用 5590–5599 段；用户实例 5555/5557 不占用）+ 固件为当前构建产物 + 服务端可达性按场景要求（离线场景反需**不可达**）。历史分工：运行项由用户在自有实例复测并回贴日志。

```
期望日志序列（20261020_wake 按现码锚点重述，旧字面已废止）：

① 钟表态 REPL wake（云端就绪）
   wake: wake request: hi
   state: 主轴状态变化 Clock -> AiChatting（一级 Running -> Running）
   wake: detection=off
   wake: ack
   wake: prompt=i_am_here
   wake: send wake word detected: hi
   wake: emote=neutral
   emote: emote=neutral (转发数字人)
   xiaozhi: start chat (running)

② 熄屏后 wake（AC-14 两段迁移）：先 Clock（恢复可交互）→ 再次 wake 才 AiChatting

③ 非运行态早期 wake（AC-12）：出现 wake request: 而无 state: 迁移行

④ 会话中再次 wake（AC-13）：wake: abort (reason=wake_word) → 重走 ①，状态不离开 AiChatting

⑤ 服务端不可达（AC-10/11/20②/26）
   wake: prompt=network_unavailable
   wake: emote=crying → emote: emote=crying (转发数字人)
   （30s 后）emote: emote released (小猫回归 neutral)
   或（静默超时后）xiaozhi: stop chat (stopped) → state: 主轴状态变化 AiChatting -> Clock
   随后再次 wake 仍触发 ①（AC-15 可再次唤醒）
   ※ 不出现"失败事件 → 立即回退"（该出口无生产者，AC-26/UT-13）

⑥ 窗口期 / 重协商（AC-11/AC-20①）：wake: prompt=network_connecting，状态不迁移；
   云端就绪后 emote=neutral + start listening；服务端日志须见 hello 重协商与唤醒词上报成对（UT-21）

⑦ 未绑定（AC-22… 实为 AC-25，条件项）：wake ⇒ 进入绑定停留态 + wake: prompt=need_binding，
   无 start chat、无 send wake word detected；绑定后 wake 恢复正常（判据真源 xiaozhi-service AC-35）

⑧ 虚假唤醒核对（AC-2）：启动至运行态全程不出现 wake: detected（现码无生产者，应为恒定事实）
```

- 不可达判定：环境不满足（端口被占 / 实例卡 boot 无输出 / 服务端不可达且非离线场景）时记 `SKIPPED(env)` 于 `.loop-state.json`，**不判 FAIL、不伪造 PASS**。本组件自 2026-09-23 起所有运行项均为"待用户侧"。

## 7. 宿主机测试

当前**无** host 用例：唤醒方向判定与响应分支与框架类型/总线/`esp_timer` 耦合（可测性偏差见 `plan.md` §4 说明项）。改进候选：抽"唤醒方向判定"与"C 轴三分支选择"为零依赖纯函数走 ctest（参照 xiaozhi-service `test/xiaozhi` 范式），列 tasks 未闭环候选，非任何 AC 判据。

## 8. 已知环境偏差

- 切板不自动生效：已有 `build/` + `sdkconfig` 时须删 `sdkconfig` 重配（历史 known_issue，V2 首轮即因误判纠正）。
- 呈现层的两个旧运行锚点（呈现引擎进入日志、"帧已送显"日志）在现码不可观测（后者被注释停用），故 V6/AC-21 运行判据以转发日志序列为准（`api.md` §4 偏差⑤）。
- 提示音为日志占位兑现（REQ-21 明示非目标项），"听不到反馈"不构成 AC 判据失败。

## 变更记录

- `20261020_wake` 迁移新建：命令自旧 `design.md` §六/§七（V1~V6）与旧 `tasks.md` 各轮 VERIFY 判据迁入，符号与路径按现码重述（偏差③/④/⑤/⑥），并新增 TP-8/9/13/15/17/18/19 的结构断言；本迁移轮为纯文档改动，**未执行任何构建**，历史构建值原样留档。
