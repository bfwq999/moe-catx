# SPEC 完成报告：20261101_task-launcher 统一任务栈分配机制（需求级变更记录，SPEC 各轮逐轮追加不覆盖）

## 第 1 轮 · 2026-11-01（新建 · 契约冻结）

- **落盘清单**：
  - `specs/changes/changes.md` 追加本需求行（状态=进行中）；`specs/changes/20261101_task-launcher/requirement.md` 新建（原始需求原文 + 用户三向拍板口径 + 现状证据 + U-1~U-3）。
  - `specs/specs/framework/specify/spec.md`：新增 F-9 统一任务创建与栈水位监控（AC-74~79）；跨功能性基线新增「任务资源基线」条；末尾变更记录追加。
  - `specs/specs/framework/specify/checklists.md`：本需求分节（CHK-2~5 + DEC-7~9）全部人工答复采纳推荐、口径回写设计份后**已删除**（留痕一行，过程查 git）。
  - `specs/specs/framework/specify/design.md`：头部新增 SPEC 增量日志区；新增 §5 机制设计节（方案总览与关键取舍 + §5.2 迁移点原值平移基线表 26 处）；变更记录追加；原 §5 变更记录顺延 §6。
  - `specs/specs/framework/specify/xiaozhi-esp32-embedded2-api.md`：新增 C-1 §8 `TaskSpec`/`TaskLauncher` 契约（**已冻结 2026-11-01**）；头部补宪法符合性注记；变更记录节新增。
  - `specs/specs/framework/specify/data-model.md`：新增 §10 任务域（TaskDomain/TaskCriticality/TaskSpec、监控 Kconfig 四键、第三方外部登记六任务、task 子层落位与聚合脚本扩展；**已冻结 2026-11-01**）。
  - `specs/specs/framework/specify/integration-test.md`：新增 IP-6/IP-7（矩阵两行 + 小节）+ 本期不做表追加运行级耗尽注入项。
  - `specs/specs/framework/specify/quickstart.md`：新增 §9 F-9 验证命令（AC-74~79 扫描/聚合/host ctest/QEMU 观测）；原 §9/§10 顺延 §10/§11。
  - 八个联动组件（xiaozhi-service/ota/clock-theme/sleep/digital-human/qemu/board-moe/board-waveshare-amoled-175c）：各 `specify/spec.md` 追加「20261101_task-launcher 迁移登记」变更记录节、`specify/checklists.md` 追加「无待澄清项」分节（F/AC 正文零改动）。
  - 无新建组件（`specs/specs/specs.md` 不动）；影响聚合根 9、子工程 1（xiaozhi-esp32-embedded2）；目标分支 `feat/20261101_task-launcher`（仅记录）。
- **执行摘要**：AI 自查自改 1 轮（F-9 落位格式复核通过；F 正文零实现符号、AC 判据可自动化）；CHK 4 条全部人工答复（采纳推荐 4）；DEC 3 条全部人工答复（采纳推荐 3）；NEEDS CLARIFICATION 清零；基础设施选型：任务创建门面/监控为框架机制层自研薄封装（复用 FreeRTOS `xTaskCreateWithCaps`/`uxTaskGetStackHighWaterMark`/`heap_caps_*` 原生能力，无第三方候选必要——非基础设施选型场景，未触发 I-8.2）；宪法门禁：design 头部以子工程 AGENTS.md 为基准核对通过（关键点：栈总账分层自持保住 `main → board → framework` 依赖方向；框架零业务不受影响），api 头部补记通过；回写触及清单：F-9 新增、AC-74~79 新增、design §5/§5.2、api §8、data-model §10、integration-test IP-6/IP-7、quickstart §9、跨功能性基线「任务资源基线」。
- **AC 覆盖表**（本需求触发 AC 全集）：

| AC | 设计条目（真源） | 冻结态 |
| --- | --- | --- |
| AC-74 创建点收口 | api §8（白名单口径）+ design §5.1 + data-model §10（脚本规则①）+ quickstart §9 扫描 | 已冻结 |
| AC-75 栈总账单点真源 | design §5.1（分层自持+脚本聚合）+ §5.2 基线表 + data-model §10（脚本规则②）+ quickstart §9 聚合 | 已冻结 |
| AC-76 放置回退与失败上报 | api §8（失败语义）+ design §5.1 + quickstart §9 host ctest + IP-7（UT-77） | 已冻结 |
| AC-77 常驻水位监控 | design §5.1 + data-model §10（Kconfig 四键）+ IP-6（UT-78） | 已冻结 |
| AC-78 第三方登记 | data-model §10 外部登记表 + api §8 | 已冻结 |
| AC-79 迁移零回归 | design §5.2 基线表 + quickstart §9 diff 口径 + IP-6 断言④ | 已冻结 |

  `integration-test.md` 集成点矩阵缺口数：**0**（IP-6/IP-7 均有承载锚点；运行级耗尽注入已登记本期不做表并给升级条件）。
- **下一步就绪**：CHK/DEC 全部闭环、契约（api §8 + data-model §10）已冻结、集成点缺口 0——**可进 ③ IMPLEMENT**（tasks 按本需求自动派生：framework task 子层实现 + 26 处迁移 + 聚合脚本扩展 + UT-77/UT-78 + 八组件迁移任务）。
