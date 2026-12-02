# Waveshare 1.75C 板改造完成报告（合并总工单 20261020_board-waveshare-amoled-175c）

> 本文件聚合 3 个需求/增轮的完成报告（需求原文见 `requirement.md` 对应分节）。VERIFY 判定明细另见组件 `specs/specs/board-waveshare-amoled-175c/.loop-state.json` 与 `spec/spec.md` 验证状态汇总段。已闭环分节逐轮追加不覆盖。

## 20260918_board-waveshare-amoled-175c（WiFi STA 主链路）

#### [specify→implement] 2026-09-18 首轮（VERIFY PASS：AC-1~7 全绿）

- **实现**：`WifiNetworkDevice::Init()` 落地无线栈底座 + 站点/地址事件注册 + `TryStartSta` 凭据守卫起连（读 `framework::Provision` 凭据、`esp_wifi_set_config(WIFI_IF_STA)`、含 STA 位模式、无凭据不启）；`IP_EVENT_STA_GOT_IP` ⇒ `up_=true` + `EmitNetworkUp`；断开 ⇒ `EmitNetworkDown` + 板级 `kStaMaxRetry=5` 计数重连；`StartConfigAp/StopConfigAp` APSTA↔STA/NULL 回落共存；配网态守卫与 `Init` 重入策略与 QEMU 板一致；框架零 `esp_wifi` 依赖、零新增事件/状态。
- **验证**：TP-1 结构断言（cc 命中 13 / h 命中 4、框架 esp_wifi 计数 0）；TP-2 双板构建 EXIT=0（1.75C embedded2.bin 0xe5020，旧「删 sdkconfig」有效判定 + 默认 QEMU 重建重打包）。
- **偏差**：① 五项实现细节（`wifi_started_` 共用、APSTA 共存、固定上限计数未落递增退避、authmode OPEN、凭据经统一存储读）回写旧 design。真机 TP-3 可选未跑（转 V1）。
- **后续演进注记**：本批板级自持的失败直投与重连计数于 2026-09-20 整体上移框架（见 20261020 轮对齐修正），系统级 REQ-3/4 效果不变且体验增强（密码错即时判失败）。

## 20260919_board-waveshare-amoled-175c（缺陷修复：存储分区与显示）

#### [specify→implement] 2026-09-19 缺陷批 + 同日契约翻转轮（VERIFY 结构 PASS；构建级由旁证轮达成）

- **规格**：真机报障（分区缺失、TX 缓冲分配失败、cache msync err=258）超出既有 REQ/AC 覆盖面，按同源判定回原 spec 追加 REQ-8/REQ-9 + AC-8/AC-9（不走 bug 豁免），状态 done→implementing。
- **实现**：帧缓冲 `heap_caps_aligned_alloc(32, PSRAM)` + `Refresh()` 逐行 `draw_bitmap`（TP-5 命中、双板构建 PASS）；镜像 BLOCK_COUNT 256→2048（1MB→8MB 对齐分区）；littlefs 分区命名当日两态——缺陷批 `assets`→`storage`，同日（二）用户决策选项三**彻底回退上游约定**：`assets`/`/assets` 终态，波及框架 `storage.cc` 标签与 base path、双板 `partitions.csv` 同名、CMake `--partition-name`/`esptool_py_flash_to_partition`、`gen_qemu_flash.sh`、`mkstorageimg` 注释与 `AGENTS.md` 文档（旧 tasks T-7~T-12 全列，含附带 `esp_timer.h` 补 include）。
- **验证**：TP-4 结构断言终态口径（双板 assets 同名、标签/base path、2048 块/8MB）命中；**整体构建 EXIT≠0** 被两处与改名无关的预存编译错误阻断（`provision_service.cc` 未定义符号、板级三个 `WIFI_REASON_*` 未声明），如实留档。
- **闭环旁证**（wifi-provisioning round 8/10/15，2026-09-19~21）：阻断两处后续修复/替换，waveshare 默认板构建 EXIT=0（0xeaa00/0xeb810）与双板 EXIT=0 达成；真机日志核对 C-4 维持可选未跑（转 V2）。

## 20261020_board-waveshare-amoled-175c 结构迁移 + 实现对齐

#### [migration+realignment] 2026-10-20（VERIFY：迁移自检 PASS；构建/真机 SKIPPED 如实记）

- **交付**：旧四文件 + `.loop-state.json`（原目录**保留未动**）→ 聚合根五件套 `specs/specs/board-waveshare-amoled-175c/`（spec：F-1~F-7 + 契约/基线/约束 + P-1/P-2 + 验收原则 + 验证状态汇总；unittest：TP-1~12；checklists：迁移占位已闭环；plan 五份：plan.md/data-model.md/embedded2-api.md/quickstart.md/checklist.md；tasks：历史 T1~T8 归档 + 迁移轮 T9~T11 + 未闭环 V1~V4/T12~T14；review 七节归档；`.loop-state.json` 迁移轮）+ 本合并总工单。**共享索引（specs.md/changes.md/README.md）未触碰**，移交批次收口。
- **对齐修正**（代码为事实源，grep/read）：① REQ-3/4 口径改记「板级分类投影 + 框架判定/有限重连」（板级残留三符号扫描空、框架侧在位、IDF v6.0.2 有效码核实——偏差⑤，DEC-1）；② AC-8 判据按镜像工具移位 + `--size` 参数化重写、QEMU 分区扩容注记（偏差⑦，DEC-2）；③ TP-2 有效判定更新为 sdkconfig 按板隔离 + reconfigure 防假绿（偏差⑨）；④「间隔递增退避」未落地登记（V4 观察）。
- **补录**：AC-10 选板与板级配置骨架；AC-11 输入归一 keymap（framework REQ-31 落点，旧逻辑键层符号负断言）；AC-12 PMU 先于显示上电时序 + AXP2101 电源轨（充电/SOC 检测 NOT-LANDED 分项标注）；AC-13 配网协同板级落点组（动因 wifi-provisioning REQ-13~17/20~22）；AC-14 显示输出通道组（动因 clock-theme REQ-14/font-render REQ-11~12）；`GetNetworkInterface`→EspNetwork 传输供给（websocket2/ota 本板可用前提）。
- **验证**：静态判据按 quickstart §3/§4 复跑全 PASS（含三组负断言与框架 esp_wifi=0）；构建 TP-2 与真机 TP-3/TP-12 记 **SKIPPED(env)**（并行批次禁构建 + 无真机），引用最近构建证据注日期、不冒充本轮执行。
- **遗留（转 tasks 未闭环）**：V1/V2 真机两项、V3 本板构建复跑、T12 范围缺口补批候选（音频/触摸/PMU 检测/唤醒二期/TCA9554）、T13 TEMP DEBUG 红块清理、T14 Flash 32MB 启用评估、V4 退避观察项。
- **组件状态结论**：`implementing`（对齐后的判据：台账 AC 结构面全 PASS，但构建/真机条件项未复、占位设备缺口未开批、T13 未清——不满足 done；与 `specs/README.md` 现记 implementing 一致）。
