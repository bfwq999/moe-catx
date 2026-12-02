# moecat-device · 任务清单（tasks.md）

> 组件：moecat-device；当前在途需求：无。`20261108_device-rebind`（跨账号重绑确认）已于 2026-11-08 交付归档，`20261107_device_manage` 已于 2026-11-08 交付归档。
> 任务历史查 git（本需求分支 `xiaozhi-esp32-moecat-device` 的 T-13~T-21 提交序列）与 `specs/specs/moecat-device/review/` 交付证据快照。
> 六要素：输入 / 输出 / 不变量 / 验收点(回链 AC) / 文件范围 / 验证命令。
> 事实源 = `xiaozhi-esp32-server` `/xiaozhi/device/*`（bind/list/set-default/unbind）；契约已冻结于 `specify/xiaozhi-esp32-server-api.md` S-1 抢绑语义注记。
> **范围边界**：首页设备管理卡、我的页设备入口行的任务归 `moecat-home` / `moecat-me` 各自的 `tasks/tasks.md`（CHK-6 / DEC-7），本清单不含入口 UI 任务。
> **数据模型零变更**：`t_devices` 表/字段/索引/迁移全部不动（DM-CHA-01）；本需求**无新增实体/视图/字典/菜单**，不调 vp-config、不写 DDL（守 workspace 规则「自建表禁实体配置」）。
> **跨工程基线**：两目标子工程 `AGENTS.md` 均无「跨工程基线」小节，按 I-5 只核对工程特有条款；红线见各任务「不变量」（任务历史查 git）。


> 〔2026-11-19 交付归档：本分节任务全部完成，按 ③ IMPLEMENT 阶段 C 口径清除；任务→AC→证据快照见 `specs/changes/20261118_wakenet-switch/review/20261118-wakenet-switch-delivery-evidence.md`，任务历史查 git。〕

> 〔2026-11-19 交付归档：本分节任务全部完成，按 ③ IMPLEMENT 阶段 C 口径清除；任务→AC→证据快照见 `specs/changes/20261119_inline-edit/review/20261119-inline-edit-delivery-evidence.md`，任务历史查 git（提交 206cb092→2e09a1d0→b0265a33→118cc33b）。〕

## 20261121_ai-settings-relocate 注册表单精简与详情屏编辑入口迁移
本需求目标：注册屏仅剩名称/ID 两输入框 + 注册按钮；详情屏保留唤醒词/角色只读展示、删两枚编辑图标；设置入口统一到 AI 页签
本需求独立验证：注册屏渲染恰两输入框 + 调用序列恰 bind→set-default、详情屏唤醒词/角色行无编辑图标、角色/唤醒词弹层零残留
- [x] T22 [P] 注册屏删唤醒词选择行 + 角色选择行 + 草稿随迁链（onChangeDeviceId 空串键草稿/prevIdRef）+ 弹层状态；提交调用序列简化为 bind → set-default（无 wake_word/角色绑定）
  - 输入: F-CHA-05 改写口径；输出: 表单精简后的注册屏；不变量: 名称/ID 非空校验、bind/set-default/错误提示既有行为零变更、AC-20 三来源返回口径不变；验收点: ↔ AC-2、AC-4；文件范围: 允许 xiaozhi-esp32-mobile/src/moecat/device/DeviceRegisterScreen.tsx 与 device 域 store 草稿段、__tests__/device/ 对应用例；验证命令: cd xiaozhi-esp32-mobile && pnpm jest __tests__/device -q + npx tsc --noEmit
  - 依赖: 无
- [x] T23 [P] 详情屏删唤醒词/角色两枚行级编辑图标（保留两行只读展示）、F-9 收窄为仅名称行级编辑（删唤醒词弹层与角色绑定入口分支）
  - 输入: CHK-9 裁定；输出: 详情屏编辑入口迁移后的形态；不变量: 信息卡行序 名称/ID/唤醒词/角色/状态 不变、名称编辑弹层既有行为零变更、解绑/切换/注册新设备入口零改动；验收点: ↔ AC-7、AC-32；文件范围: 允许 src/moecat/device/DeviceDetailScreen.tsx 与 F-9 对应实现文件、__tests__/device/ 对应用例；验证命令: pnpm jest __tests__/device -q + npx tsc --noEmit
  - 依赖: 无
- [x] T24 注册屏/详情屏测试更新与废止 AC 清理：AC-19/AC-21/AC-29/AC-34/AC-35 对应用例删除或改写为废止断言、AC-2/AC-4/AC-7/AC-32 用例按新判据改写、device.register.wake_word/role/role_fail 文案键清理；IT-12 集成测试落地并回填
  - 输入: 废止 AC 清单 + integration-test.md IP-12；输出: 测试与 i18n 零残留；不变量: 存量有效用例不降标准；验收点: ↔ IT-12 + grep 废止键零残留；文件范围: 允许 __tests__/device/、__tests__/it/DeviceRegisterRoleIT.test.tsx、src/moecat/i18n 或 device 域 i18n-entries、specs/specs/moecat-device/specify/integration-test.md 回填段；验证命令: pnpm jest __tests__ -q（device/it 全绿）
  - 依赖: T22, T23
- 批次排布：批2 = T22/T23 并行（不同文件）→ T24；依赖顺序：T22, T23 → T24
