# 交付证据快照：moecat-device / 20261108_device-rebind

> 需求：设备被其它账号占用时提示重新绑定（确认后抢绑、原账号自动解绑）。
> 分支：`xiaozhi-esp32-moecat-device`；worktree：`/home/leiyf/esp/xiaozhi-esp32/xiaozhi-esp32-moecat-device`。
> 契约冻结：2026-11-08（CHK-1/CHK-2/DEC-1/DEC-2 全部人工答复、均采纳 AI 推荐）；六条变更记录 `F-CHA-03`/`D-CHA-03`/`DM-CHA-01`/`API-CHA-01`/`UI-CHA-01`/`TC-CHA-01` 已置 `done`。

## 一、需求裁定（人工卡点，用户逐条答复）

- CHK-1：同账号占用维持拒绝，文案改「该设备已绑定在当前账号下」，不带跨账号占用码。
- CHK-2：原账号被抢绑后不主动推送 WS 通知（跨组件扩围，列为升级条件）。
- DEC-1：选候选 A——既有 `bind` 接口扩展（失败响应补 `code='DEVICE_BOUND_BY_OTHER'` + 请求体可选 `force:true`），无新增生产路由。
- DEC-2：抢绑不做额外校验（device_id 需物理接触设备，风险知情接受）。

## 二、实现落点（T-13~T-21，每任务一个提交）

| 任务 | 落点 | 内容 |
| --- | --- | --- |
| T-13 | `xiaozhi-esp32-server/tests/test_device_bind_rebind.py` | AC-13/AC-14 pytest（真 service+handler+临时 SQLite，先红后绿 2/2） |
| T-14 | `core/user/device.py` | `bind_device` 归属判定 + `code` + `force` 同事务删建、原账号默认顺延 |
| T-15 | `core/user/device_handler.py` | `handle_bind` 透传 `force`；`_unified` 失败体透传 `code` |
| T-16 | `device/i18n-entries.ts` + `zh.ts`/`en.ts` | 弹层四键 zh/en 译文 |
| T-17 | `device/__tests__/DeviceRegister.test.tsx` | AC-15/AC-16 四用例（先红后绿 9/9 含既有 AC-2~AC-5） |
| T-18 | `device/api.ts` | `DeviceApiResult.code?`、`toResult` 透传码、`bindDevice(id,name,force?)` |
| T-19 | `device/DeviceRegisterScreen.tsx` | 临时 Modal 弹层 + 确认携 `force:true` 重发 / 取消零请求 |
| T-20 | `__tests__/it/DeviceRebindIT.test.tsx` | IT-4 sim 通道真回环四用例 + 测试类回填 |
| T-21 | 本文件 + 台账 + loop-state | 全量回归、做差、归档 |

**回流留痕**（实现暴露的既有问题，均不降断言强度）：
1. `DeviceApi.test.ts` AC-5 严格 `toEqual` 期望随失败体新增 `code` 同步，并补 `force` 契约用例；任务卡 T-18 文件范围同步修订。
2. `DeviceRegister.test.tsx` 弹层测试装配：Modal 内 `View` 在 react-test-renderer 下产生复合+host 双节点，helper 精确化为只取 host 节点、文案递归收集去重。

## 三、验证结果（对照干净 master 基线，逐条比对）

| 验证项 | worktree（本需求） | master 基线 | 结论 |
| --- | --- | --- | --- |
| 服务端定向 `test_device_bind_rebind.py` + `test_device_unified_body.py` + `test_http_server_routes.py` | 12 passed | — | 全绿，路由表零新增 |
| 服务端全量 `pytest tests/ -q --continue-on-collection-errors` | **9 failed / 406 passed / 13 errors** | **9 failed / 404 passed / 13 errors** | 失败项与错误项逐条一致（clock_package_resolve IT-12a~f 7 + db_migration 2；clock_package_import 收集错误 + sleep 三端真实联调 IT 12 环境性 error）；passed +2 = T-13 两用例；**零新增回归** |
| 移动端定向 `DeviceRegister.test.tsx` / `DeviceApi.test.ts` / `DeviceRebindIT.test.tsx` | 9/9、13/13、4/4 | — | 全绿 |
| 移动端全量 jest | **3 failed suites / 5 failed tests / 439 passed** | **3 failed suites / 5 failed tests / 432 passed** | 失败用例名逐条一致（nav.test AC-2、MoeCatNavIT IP-1③、DeviceApiIT 三条镜像 status 断言）；passed +7 = 本需求新增单测/IT；**零新增回归** |
| `npx tsc --noEmit` | 34 errors | 34 errors | 逐条一致（既有基线：`DeviceDetailScreen` status 样式键、测试夹具缺 `status`、`MoeCatTabBar.popToTop` 等）；本需求改动文件 **0 错** |
| `eslint`（本需求 8 个改动文件） | 0 error | 0 error | 零新增 |
| `pnpm web:build` | ✓ built in 539ms | — | 通过（仅既有 `popToTop` 告警与 chunk 体积提示） |

## 四、阶段 C 做差

- AC 覆盖：AC-13/AC-14（服务端 `AC13_`/`AC14_`）、AC-15/AC-16（移动端单测 `AC15_`/`AC16_` + IT-4 同名四用例）逐条可 grep；既有 AC-1~AC-12 回归未破坏。
- 集成点：IP-5 缺口 0，IT-4 测试类已回填（移动端 `DeviceRebindIT.test.tsx` + 服务端 `test_device_bind_rebind.py`）。
- 契约红线：**零新增生产路由**（`core/http_server.py` 未改）、**零 DDL/迁移/ORM 改动**（`sql/**`、`models.py` 未改，守 workspace 自建表规范）、机制层零改动（`MoeCatResponse.code` 既存）、`t_devices` 表结构零变更。
- 改动文件 14 个，全部落在任务卡声明范围内。

## 五、基线既有缺陷登记（非本需求引入，建议后续立卡）

1. 移动端 `DeviceApiIT` 三条镜像断言缺 `status` 字段（PRESET 未同步 `DeviceRecord.status`）。
2. `nav.test.tsx` AC-2 / `MoeCatNavIT` IP-1③ 导航选中态既有失败。
3. `tsc` 34 个既有错误（`DeviceDetailScreen` status 样式键、测试夹具、`MoeCatTabBar.popToTop`）。
4. 服务端 clock_package_resolve / db_migration 9 失败 + clock_package_import 收集错误 + sleep 三端 IT 12 个环境性 error。

> 结论：本需求交付闸门通过（零新增失败/错误、AC 全覆盖、契约红线守住）；以上基线缺陷如实登记，不伪造 PASS。
