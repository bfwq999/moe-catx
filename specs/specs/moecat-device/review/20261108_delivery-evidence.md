# moecat-device · 20261107_device_manage 交付证据快照（阶段 C，2026-11-08）

> 本文件为需求交付归档的任务→AC→证据快照（tasks 分节与 loop-state.json 清除前的留存，④ 代码审核复核输入）。提交历史查 git（分支 `xiaozhi-esp32-moecat-device`，合并后主干可溯）。

## 1. 提交链（需求分支 worktree `xiaozhi-esp32-moecat-device`）

| commit | 内容 |
| --- | --- |
| `5d39cb2` | 服务端设备四接口响应体统一化（F-CHA-02）：`device_handler.py` handler 层映射 + `tests/test_device_unified_body.py` 7 用例 |
| `032a16d` | 设备域重构 T-1~T-6：api.ts / store.ts / nav.ts / persist+assemble / 两屏重写 / i18n 31 键 / slices.ts 删除 / home+5 测试夹具同步 |
| `815c54f` | 合并 master（并行 moecat-me 交付 721b28c 入线；zh/en 文案冲突解决——device 31 键 + me/privacy/help/about 域并存） |
| `cfac41d` | 合并后联动：MeScreen.test / HomeScreen.test 空台账夹具对齐 device 冻结 AC-1 镜像三态语义；api.ts 泛型收窄修复 |
| `991179d` | T-7 测试落地：单测逐 AC 4 新 2 重写 + IT-1/2/3 落地 + integration-test.md 回填 |

## 2. 六步取证核验结论（implement 阶段 C）

| 步 | 核验 | 结论 |
| --- | --- | --- |
| 1 | 集成点矩阵缺口 | IP-1~IP-4 缺口状态全 0（integration-test.md） |
| 2 | 逐条定位 IT 测试类 | IT-1→`DeviceApiIT`（6 用例 ✓）、IT-2→`DeviceNavIT`（3 用例 ✓）、IT-3→`DeviceHardwareIT`（3 用例 ✓），全部实跑通过、已回填 |
| 3 | 断言未降标准 | IT 断言到镜像值/调用序列/错误语义/元素结构层（如 AC4 断 bind→set-default 顺序 + body + 镜像重排；AC9 断 DELETE 路径 + 顺延 currentId）；无「不抛异常」级弱断言 |
| 4 | 装配同构 | 三 IT 均真渲染 MoeCatApp 全链（Store→Gate→Comm→NavigationContainer）；IT-3 硬件注入走真实下行帧链路（sim push→frame.ts→登记校验→comm 写分区），不直喂 store；IT-1 应答器按服务端语义建模（bind 追加/顺延/重排） |
| 5 | 单测断言深度 | 结构化产物断言到值类型与元素结构层（DeviceStore 镜像 toEqual 全形、DeviceApi 载荷 toEqual + typeof isDefault、DeviceRegister 插值全文、DeviceDetail 弹层 testID 集合）；mock 边界仅替身机制层（comm / MoeCatStoreProvider.useStore），常量取真实 zh locale |
| 6 | AC 覆盖按号对账 | AC-1~AC-12 全部 `grep` 命中带 AC 号测试（单测 `AC-n` 连字符 + IT 用例 `ACn_` 下划线双轨；DeviceApiIT 用例名 AC4_/AC5_/AC6_/AC9_/AC10_/AC12_、DeviceNavIT AC1_×3、DeviceHardwareIT AC11_×2） |

覆盖面统计：核对 12 条 AC（0 waived、0 本期不做）、4 个集成点/3 组 IT、设计要求 9 项（§2 方案六点 + DEC-8/DEC-9）、服务端契约 4 接口 + 基线 `MUST`（移动端 AGENTS 零色值/零文案/唯一网络出口 + 机制层零修改）。缺口四分类：**missing 0 / partial 0 / contradicts 0 / unrequested 0**。

## 3. 测试结果

- 移动端全量 jest：**424 passed / 2 failed / 7 skipped**——2 failed 均为 master 既有基线失败（`nav.test` AC-2、`MoeCatNavIT` IP-1③，合并前已在 master 复现同败），本需求**零新增失败**；设备域 9 套件 53 用例全绿。
- 服务端 pytest：`tests/test_device_unified_body.py` 7/7 全绿；全量 372 passed / 9 failed——9 失败与 master 基线逐条一致（clock_package_resolve IT-12a~f、db_migration×2、clock_package_import 收集错误），**零新增回归**。
- tsc：仅剩既有基线 1 错（`MoeCatTabBar.tsx` popToTop，非本需求引入，master 同错），本需求文件 0 错。

## 4. 疑点与遗留（交 ④ 代码审核裁定）

1. **`{replace:true}` 未实现**（P3）：spec P-2 注册成功后 `navigateTo('DeviceDetail',{replace:true})`——机制层 navigateTo 无子页 replace 能力（同 tick 双 dispatch 读旧状态，nav/index.ts 已注），按最小合理实现压栈，返回键回注册屏。
2. **解绑唯一设备空态 ping-pong 边界**（P3）：详情屏空镜像一次性守卫回注册屏后，返回键回详情会再触发空态分发（AC-9 的 F-1 回注册屏口径与栈式导航的交互边界）。
3. **基线既有缺陷登记**：`MoeCatTabBar` popToTop tsc 错误、`nav.test` AC-2、`MoeCatNavIT` IP-1③——非本需求引入，建议 ④ 一并立卡。
4. **set-default 失败不阻断注册**（设计未定分支，最小合理实现）：bind 成功后追加 set-default 失败仍进详情（设备已绑定，真相以服务端为准），记提交说明。

## 5. 交付物清单

- 服务端：`xiaozhi-esp32-server/core/user/device_handler.py`（统一体改造）+ `tests/test_device_unified_body.py`
- 移动端：`src/moecat/device/{api,store,nav,persist,assemble,i18n-entries}.ts`、`DeviceRegisterScreen.tsx`、`DeviceDetailScreen.tsx`（slices.ts 删除）；`src/moecat/home/{HomeScreen,EntryCards}.tsx` 类型路径同步；`i18n/locales/{zh,en}.ts` device 域 31 键
- 测试：`src/moecat/device/__tests__/`（DeviceApi/DeviceNav/DeviceRegister/DeviceDetail/DeviceStore/DeviceAssembly）、`__tests__/it/{DeviceApiIT,DeviceNavIT,DeviceHardwareIT}`；夹具同步 MeScreen.test/HomeScreen.test/4 个 home IT
- 文档：本组件五件套回流（F-CHA-02/D-CHA-02）+ integration-test.md 测试类回填 + data-model 弹层按钮键/device.add 补登记
