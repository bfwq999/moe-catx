# 20261119_inline-edit · ③ IMPLEMENT 交付证据快照

> 交付闸门（2026-11-19）通过后归档：任务→AC→证据快照（③ 阶段 C 口径：过程数据不留痕，本快照即任务历史）。分支 `xiaozhi-esp32-moecat-device-inline`（worktree `/home/leiyf/esp/xiaozhi-esp32-inline`），合并主干后 worktree 清理。

## 1. 任务 → AC → 证据对账

| 任务 | 回链 AC | 证据 |
|---|---|---|
| T1 i18n 键集换代 | AC-33/34/35 文案键齐备 | 提交 `2e09a1d0`；退役键 7 个全仓 grep 0 命中（`device.detail.edit` 按钮 / `edit_title` / `edit.name` / `edit.wake_word` / `edit.save` / `edit.saving` / `device.edit.title`）；新增 `device.detail.edit.icon` / `device.detail.edit.name_title` / `role.select.bind_fail`；zh/en 全量必填同改 |
| T2 角色选择屏 detail 即选即绑 | AC-35 | 提交 `b0265a33`；`RoleSelectScreen` mode='detail'：屏内恰一次 `bindRole` → `setCurrentRole` + `syncDevicesFromServer` → `goBack`；失败停留就地提示；暂存模式行为零变更（role 定向用例全绿） |
| T3 详情屏行级编辑改版 | AC-7（改写）/ AC-32 / AC-33 / AC-34 | 提交 `118cc33b`；`DeviceDetailScreen`：角色行挪信息卡紧随唤醒词行、三行行尾 SVG 编辑图标（tokens）、名称弹层（trim 非空校验 → `updateDevice` 仅携 name）、唤醒词清单弹层（选中即 `updateDevice` 仅携 wakeWord）、「编辑设备」按钮与样式删除 |
| T4 DeviceEditScreen 废止清理 | AC-7（路由节点 0） | 提交 `118cc33b`；`DeviceEditScreen.tsx` / `DeviceEdit.test.tsx` / `DeviceEditIT.test.tsx` 删除；`registry.ts` import / 屏 ID 类型成员 / 注册行三处移除；nav/header/拓扑穷举计数同步（30→29、24→23、29→28、24→23）；`DeviceDetailRoleIT` 改用 DeviceSwitch 子屏验返回聚焦链路 |
| T5 单测逐 AC 派生 | AC-7/32/33/34/35 | `DeviceDetail.test.tsx`：AC-7 重写（编辑按钮节点 0 + 三图标齐备）、AC-32（行序 + 图标恰 3 枚 host 口径）、AC-33×3（空值零请求 / 成功仅携 name + 刷新回显 / 失败弹层保留镜像不变）、AC-34×3（选中即存仅携 wakeWord / 遮罩取消零请求 / 失败就地提示）、AC-35 导航断言（`navigateTo('RoleSelect',{deviceId,mode:'detail'})`）；测试名带 AC 号可 grep |
| T6 IT-8 改写落地 | AC-33/34/35 编排 | `__tests__/it/DeviceInlineEditIT.test.tsx` 8 用例全实跑（真装配 MoeCatApp 全链 + sim 有状态应答）；integration-test.md IT-8 已回填改写口径（TC-CHA-04） |
| T7 完工检查 | 全量 | 见下节闸门记录 |

## 2. 交付闸门记录

- **AC 全覆盖做差**：本需求相关 AC-6/7/8/9/10/11/12/31 既有口径零回归（device 域定向全绿）+ 新增 AC-32/33/34/35 全覆盖带号 grep；AC-26/27/28/30 随 F-8 废止剔除判定（spec 留痕）。缺口四分类：missing 0 / partial 0 / contradicts 0 / unrequested 0。
- **集成点矩阵缺口 0**：IP-8 承接方改写（IT-8 `DeviceInlineEditIT`）已实跑回填；其余 IP 零变更。
- **单测/集成测试**：定向 12 套件 107 用例全绿；全量 jest `715 passed / 5 failed`——5 例失败与 master 基线**同集零新增**（`header-shell` titleKey 静态计数漂移 ×1、`OfflineForm` NavigationContainer 既有 ×3、`MoeCatSleepScreenIT` registry 计数漂移 ×1；三处均为存量基线漂移、与本改动文件零交集，本改动方向使其计数向 expected 靠近 1）。
- **tsc**：全仓 `tsc --noEmit` 错误集与 master 基线相同（DeviceRecord.status 缺失类存量 + request.ts 转换存量），本改动文件零新增错误。
- **eslint**：定向（device/role 域 + registry + 新旧测试）0 errors（warnings 均为存量 no-void）。
- **服务端 / 设备端 / 机制层 moecat-app 零改动**：`/xiaozhi/device/update` 单字段「缺省不改」与 `/xiaozhi/app/roles/bind` 均既有契约；零 DDL、零 vp-config。

## 3. 提交序列

- `206cb092` docs: SPEC 落盘（spec.md F-CHA-05 / mobile-ui UI-CHA-04 / data-model DM-CHA-04 / integration-test TC-CHA-04 / loop-state / 台账）
- `2e09a1d0` T1 i18n 键集换代
- `b0265a33` T2 角色选择屏 detail 即选即绑模式
- `118cc33b` T3~T6 详情屏行级编辑 + DeviceEditScreen 废止 + IT/单测
- （本提交）T7 归档：DeviceHardwareIT 编辑入口 testID 同步 + 证据快照 + 清 tasks 分节 + 删 loop-state

## 4. 遗留与升级条件

- 无 BLOCKED；真机/Web 冒烟手测归 ⑤ 用户验收。
- 存量基线漂移（titleKey/registry 静态计数、OfflineForm 装配）建议另立卫生需求处置，本需求不静默扩围。
