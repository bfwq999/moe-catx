# 20261117_device-switch_page 交付证据快照（任务 → AC → 证据）

> ③ IMPLEMENT 阶段 C 归档留证（交付闸门通过、自动合并主干后本需求 tasks 分节与 loop-state.json 即删，任务历史查 git：分支 `xiaozhi-esp32-moecat-device` 提交 089c945e → 50a01e9f → 生产码/单测/IT 各批 → 归档提交）。
> 服务端 / 设备端 / 机制层 moecat-app 零改动（本需求纯移动端编排改版）；涉及的生产提交均在需求分支内。

## 1. 交付物清单

| 类别 | 交付物 | 落点 |
| --- | --- | --- |
| 生产码 | 设备切换页（F-7） | `xiaozhi-esp32-mobile/src/moecat/device/DeviceSwitchScreen.tsx`（新增） |
| 生产码 | 编辑设备页（F-8，弹层改页面） | `src/moecat/device/DeviceEditScreen.tsx`（新增） |
| 生产码 | 详情屏改版（右上角切换入口 + 编辑跳页 + 两弹层移除） | `src/moecat/device/DeviceDetailScreen.tsx` |
| 生产码 | 注册屏改版（角色行 + 成功流返回来源屏 + 角色绑定链） | `src/moecat/device/DeviceRegisterScreen.tsx` |
| 生产码 | 角色选择屏改版（逐项「选择」、底部按钮与 bind 模式移除） | `src/moecat/screens/role/RoleSelectScreen.tsx` + `role/nav.ts`（xiaozhi-service） |
| 登记处 | 屏注册 +2 行（DeviceSwitch/DeviceEdit） | `src/moecat/nav/registry.ts` |
| i18n | device 域 +5 新键（switch.title/fail、edit.title、register.role/role_fail）、弹层 2 键退役；role 域 +pick、confirm/skip/fail 退役 | `device/i18n-entries.ts`、`screens/role/i18n-entries.ts`、`locales/{zh,en}.ts` |
| 测试 | 单测 9 套件 + IT 8 套件（IT-5 改装、IT-6/7/8 新建、DeviceEditIT/DeviceDetailRoleIT/DeviceApiIT/DeviceRebindIT/roleSelect.it 改装） | `__tests__/it/`、`src/moecat/device/__tests__/`、`__tests__/role/` |
| spec 增量 | moecat-device（F-CHA-01/裁定回写、D-CHA-04、DM-CHA-02、UI-CHA-02、TC-CHA-02）+ xiaozhi-service（F-CHA-02、MOB-CHA-02、TC-CHA-06、D-CHA-06） | `specs/specs/{moecat-device,xiaozhi-service}/specify/` |
| 附带 | 外壳静态扫描助手精度修正（feedback 候选 FB-20261118-nav-shell-scan-precision，待挑选） | `__tests__/helpers/nav-shell-scan.ts` |

## 2. 任务 → AC → 证据对账

| 任务 | 覆盖 AC | 证据（测试名带号可 grep） | 结果 |
| --- | --- | --- | --- |
| T-22/T-46 i18n 键集 | DM-CHA-02 / AC-19 / AC-21 | `pnpm test` 全绿 + tsc 键集类型机判（schema 引入） | passed |
| T-23 屏注册 +2 | AC-22 / AC-26（外壳标题） | `nav.test.tsx`（注册表 31 行穷举）+ `MoeCatNavIT`（拓扑穷举 30）+ `MoeCatHeaderIT` IT-13①（25 外壳屏逐屏头部=1） | passed |
| T-24 DeviceSwitchScreen | AC-22, AC-23, AC-24, AC-25 | `DeviceSwitch.test.tsx`（AC22_/AC23_/AC24_/AC25_）+ IT-6 `DeviceSwitchPageIT`（AC22_/AC23_/AC25_/AC24_ sim 回环）+ `DeviceApiIT` AC10_ | passed |
| T-25 DeviceEditScreen | AC-26, AC-27, AC-28 | `DeviceEdit.test.tsx`（AC-26/27/28 describe 组）+ IT-8 `DeviceEditIT`（AC26_/AC27_/AC28_ 八用例） | passed |
| T-26 详情屏改版 | AC-6, AC-7, AC-8, AC-9, AC-10, AC-11 | `DeviceDetail.test.tsx`（AC-7 四入口+弹层节点 0、AC-10 跳切换页）+ `DeviceHardwareIT`（AC11 只读交互面改装） | passed |
| T-27 注册屏改版 | AC-2, AC-3, AC-4, AC-5, AC-16, AC-19, AC-20, AC-21 | `DeviceRegister.test.tsx`（AC19_/AC20_/AC21_ + AC-4 三连序列）+ IT-7 `DeviceRegisterRoleIT`（AC19_/AC20_ 三样本/AC21_）+ `DeviceApiIT` AC4_/AC5_ + `DeviceRebindIT` AC16 | passed |
| T-28 IT-6 | IP-7 / IT-6 | `DeviceSwitchPageIT` 四用例实跑 | passed |
| T-29 IT-7/IT-8 + IT-5 改装 + IT-4 注记 | IP-8 / IT-7, IT-8 + IP-6 / IT-5 + IP-5 / IT-4 | `DeviceRegisterRoleIT` 五用例、`DeviceEditIT` 八用例、`DeviceSwitchOnlineIT` 三用例（装配改装后实跑）、`DeviceRebindIT` AC16 用例改装 | passed |
| xiaozhi-service T-46~T-48 | AC-109（IP-17 / IT-17） | `roleSelect.test.tsx`（逐项选择零请求、底部按钮废止）+ `roleSelect.it`（断言③④改版四用例） | passed |
| T-30 全量验证 | SC-1 | `pnpm test`：**718 passed / 0 failed**（4 skipped 环境档；仅剩 master 存量坏套件 header-shell + OfflineForm 共 4 测——本需求净修 3 套/14 测）；`tsc --noEmit` 与 master 同集零新增（净修 3 条）；`eslint` 本需求触碰文件零 error | passed |

## 3. AC 全量做差结论（spec.md 全量 AC-1~AC-28）

- AC-1~AC-18（既有）：行为口径除 AC-2/AC-4/AC-7/AC-10/AC-16/AC-17~18 入口与成功流随本需求改版外零变更，全部有带号测试且实跑通过。
- AC-19~AC-28（本需求新增）：全部实现并带号可 grep（见 §2），无 missing / partial / contradicts；无「本期不做」条目。
- 实现期口径修正 1 处：AC-21 角色绑定失败呈现由「返回来源屏+提示」修正为「停留注册屏+提示可见」（提示跳走不可见即失真）——spec 已同步回改、提交说明留痕。

## 4. 缺口四分类统计

missing: 0 / partial: 0 / contradicts: 0 / unrequested: 1（DeviceSwitchScreen 聚焦刷新在失败态后跳过重拉的 `busyRef` 防抖分支——超出 AC 字面、属防重复提交的合理防御，登记待 ④ 判定保留或删除）

## 5. 遗留与升级条件

- ④ 代码审核 / ⑤ 用户验收：合并后主干进行（真机三端表现归 ⑤）。
- feedback 候选 `FB-20261118-nav-shell-scan-precision`（外壳扫描助手精度修正判据沉淀）待用户挑选。
- master 存量坏套件 `header-shell.test.tsx` / `OfflineForm.test.tsx`（与本需求无关，未触碰）。
