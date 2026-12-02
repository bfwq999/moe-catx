# feedback 候选：静态门禁未覆盖「会读 flash 的 kInternalFirst 任务静默回退 PSRAM」

- 来源：2026-11-29 实机闹钟到点崩溃复盘（`alarm_dispatch` 任务读 NVS 关 cache 触发 `esp_task_stack_is_sane_cache_disabled` 断言复位）。
- 现象：`alarm_app.cc` / `reminder_app.cc` 的到点分发任务用 `TaskDomain::kInternalFirst`（16KB），片内连续块不足时 `DecidePlacement` 静默回退 PSRAM；作业内 `SendUserText → StartChat → Binding::IsBound → nvs_get_u8` 触发 `esp_partition_read` 关 cache，栈指针在 PSRAM 即断言复位。此前 `check_task_caps.sh` 规则 4/5 只硬编码 `tcp_receive` / `dhuman` 两个特例，未覆盖这类新出现的读 flash 短命任务。
- 影响：同类 bug 在新增「kInternalFirst + 读 flash」任务时可反复引入，AGENTS.md 的「读 flash 栈必须片内」红线缺少可执行门禁兜底。
- 规范漏洞判断：`test/boot/check_task_caps.sh` 的栈落域静态检查是「点名特例」而非「按读 flash 语义扫描」，新任务绕过即漏检；`TaskDomain::kInternalFirst` 的「不足回退 PSRAM」语义对读 flash 任务天然危险，但框架层无 `kInternalOnly`（禁止回退）域可让玩家明确声明。
- 回流落点建议（不实时回补，待用户挑选）：
  - 单工程特有 → `xiaozhi-esp32-embedded2/AGENTS.md`「内存与任务栈纪律」增一条：新增任务若同步读 flash（NVS / littlefs / esp_partition），禁止用可回退 PSRAM 的域，须走共享 worker 片内静态栈或明确禁回退；静态门禁按此语义扫描而非点名特例。
  - 框架层（如采纳）→ `framework` 组件 `TaskDomain` 评估新增 `kInternalOnly`（禁止回退 PSRAM），从类型语义上杜绝误用；属跨模块契约变更，须走 framework spec。
- 处置记录：本次已先补 `check_task_caps.sh` 规则 10（扫描 alarm/reminder 分发点必须走 `SubmitUrgent` 共享 worker），属本次修复范围内的门禁补强；框架层 `kInternalOnly` 不在本次范围。
- 状态：候选（待用户从 feedback 挑选后按 I-4.4 路由落地）。
