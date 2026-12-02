# review.md — board-waveshare-amoled-175c 代码审核与验证留档（按需求 ID 分节）

> **测试追溯指针**：本留档中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> ⑦ 代码审核与验证留档（过程审计、非现状五件套，交付不清除）。历史各轮验证结论按旧 `.loop-state.json` 与旧 `tasks.md` V/C 项归档于此；组件现状以 `spec/` 与 `plan/` 为准。命令判据见 `plan/quickstart.md`。

## 首轮：WiFi STA 主链路（REQ-1~7，2026-09-18）
- **AI 初审**：UT-1 结构断言全命中（网络实现源命中凭据读取/站点配置起连/事件注册/就绪与断开投递，cc 命中 13、声明头命中 4）；框架 `esp_wifi` 计数 0。UT-2 双板构建：1.75C 有效判定（旧删 sdkconfig 口径）EXIT=0（embedded2.bin 0xe5020）、默认 QEMU 重建 EXIT=0 并重打包。AC-1~7 全 PASS（当时 AC-3/AC-4 按板级直投/自持重连口径判定）。
- **偏差**：① 实现细节五项（`wifi_started_` 共用/APSTA 共存/`kStaMaxRetry=5` 固定上限**未落间隔递增退避**/authmode OPEN/凭据经统一存储读）——其中"递增退避"从未落地为本次迁移复核出的**文案残留**（见末节）。
- **可选未跑**：C-2（UT-8 真机联网）无真机，不阻塞收敛（转 V1）。

## 缺陷修复批次（REQ-8/9，2026-09-19）
- **AI 初审**：UT-10 命中（帧缓冲 32 对齐 + 逐行 draw_bitmap）双板构建 PASS；UT-9 当时按 `storage` 命名断言命中、`BLOCK_COUNT=2048`、镜像 8MB。
- **矛盾登记（迁移复核）**：旧 `.loop-state.json` 记 status=done、AC-8 PASS 且证据行为 `partitions.csv 含 storage,data,littlefs` 与 `build/storage.bin`——属**契约翻转前的口径**；同日（二）翻转轮改判 `assets` 后，旧 tasks V-2 复跑结构断言命中但**整体构建 EXIT≠0**，被两处与改名无关的预存编译错误阻断（`provision_service.cc` 未定义符号属 wifi-provisioning 范围；`waveshare_network.cc` 三个 `WIFI_REASON_*` 未声明属 IDF v6.0.2 兼容问题）。旧 loop-state 的 done 未覆盖该阻断事实——**旧状态文件与旧 tasks 自相矛盾，迁移时据实重述**（旧目录原样保留不改）。

## 契约翻转轮（REQ-8/AC-8 终态，2026-09-19）
- 用户决策选项三：`storage`/`/storage` 彻底回退上游 `assets`/`/assets`；波及框架挂载/双板分区/CMake 烧写链/`gen_qemu_flash.sh`/工具注释/AGENTS 文档同轮改名（T-7~T-11 + 附带 T-12 补 include）。AC-8 最终口径以 `assets` 为准（中间态 `storage` 仅存历史）。

## 阻断修复与构建恢复（旁证：wifi-provisioning round 8/10/15，2026-09-19 ~ 09-21）
- 预存阻断两处后续在 wifi-provisioning 各轮闭环：其 round 8/10 记 **waveshare 默认板 `idf.py build` EXIT=0**（embedded2.bin 0xeaa00/0xeb810，app 分区余 77%）；round 15 记 **双板 EXIT=0** 且修正"build 不触发 reconfigure ⇒ 假绿"判定口径（本组件 quickstart 继承）。板级 `WIFI_REASON_*` 随 REQ-20/21 上移轮换用有效码（本迁移轮已在 IDF v6.0.2 头文件逐一核实）。旧 V-2/C-5 的"待重验收敛"至此达成构建级证据（转 V3 复跑登记）。

## 职责上移与竞态修复轮（REQ-3/4 口径变更源，2026-09-20/21）
- 板级删除重连计数与失败直投、断开携带 `NetworkDownInfo`；框架补投失败事件与计数重连（UT-12"板级残留 CLEAN"断言在其台账）；C26 修复 `up_` 短路/看门狗自清。系统级"失败可观测/有限重连"效果经其 AC-26/27 验证（密码错即刻判失败，体验 ~44s→即时）。本迁移据此修订 AC-3/AC-4 表述（DEC-1），AC 原号保留。

## 20261020_board-waveshare-amoled-175c 结构迁移 + 实现对齐（2026-10-20）
- **AI 初审**：
  - 五件套齐套（plan/unittest.md/checklists + plan 五份 + tasks + review + .loop-state.json）；REQ-1~9 全量映射 F-1~F-7 + 基线/约束，AC-1~9 原号零变更，新增 AC-10~14、TP-6~12；**旧目录未删未改、共享索引未触碰**（本批与 ota 样板的处置差异，移交批次收口）。
  - 对齐核实（代码为事实源，grep/read）：① 漂移修正两处——REQ-3/4 板级直投/重连口径（`EmitNetworkConnectFailed`/`kStaMaxRetry`/`retry_count_` 板级扫描空、框架侧在位，偏差⑤）；REQ-8 镜像工具移位+`--size` 参数化、QEMU 分区扩容 0x9E0000、sdkconfig 按板隔离（偏差⑦⑨）；② 补录六类——选板配置（AC-10）、输入归一 keymap（AC-11）、PMU 上电时序/电源轨（AC-12）、配网协同落点（AC-13）、显示通道（AC-14）、EspNetwork 传输供给（并入 AC-13/§3）；③ 未落地如实标注——PMU 充电/SOC、触摸/音频驱动、唤醒二期、递增退避、Flash 32MB（现 16MB 测试临时）、**显示 Init TEMP DEBUG 红块残留**（T13）。
  - 静态复跑：quickstart §3/§4 判据组全 PASS（含负断言三组）；框架 esp_wifi=0 复核。构建 UT-2 本轮 **SKIPPED(env: 并行批次禁构建)**、真机 TP-3/TP-12 维持待核——**未伪造任何运行级 PASS**。
  - 旧状态矛盾（loop-state done vs tasks V-2 阻断）：迁移后统一按现状定为 `implementing`（台账 AC 虽全对齐，但构建/真机条件项未复、占位设备缺口未开批、T13 未清）。
- **遗留（转 tasks 未闭环节）**：V1/V2 真机两项、V3 构建复跑、T12 范围缺口补批候选五项、T13 调试残留、T14 Flash 评估、V4 退避观察。
- **人工终审**：待用户复核本迁移（结构变更 + REQ-3/4/REQ-8 三处口径修订 + 补录范围；除口径修订外无需求语义变更）。

## 20261028_specs-rewrite 迁移快照

> 结构重写留档：内容零丢失核验 + 旧→新映射。

- 旧→新映射：spec/spec.md → specify/spec.md；spec/checklists.md + plan/checklist.md → specify/checklists.md（合并）；plan/plan.md → specify/design.md；plan/data-model.md → specify/data-model.md；plan/embedded2-api.md → specify/xiaozhi-esp32-embedded2-api.md（改名，前缀=子工程全名）；plan/quickstart.md → specify/quickstart.md；plan/unittest.md → specify/integration-test.md（IP-1~IP-6）。
- 核验结论：旧 spec/plan 每个文件均有落点；F-n/AC/REQ/TP/UT 编号未变；路径改写 135 行（脚本 diff 计数，含复制改写与引用同步）+ tasks/review 追溯指针补写与本轮手工精修；组件内无指向 spec//plan/ 的活引用（白名单：剧本 §5 模板自述字样、宪法章节名引用等历史语境，详见台账报告）；.loop-state.json 可解析且 status 与 specify/spec.md 头部同值。
- 遗留：无
