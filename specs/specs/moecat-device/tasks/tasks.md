# moecat-device · 任务清单（tasks.md）

> 组件：moecat-device；当前在途需求：`20261202_device-info-align`（我的设备界面按原型补齐信息展示）。
> 六要素：输入 / 输出 / 不变量 / 验收点(回链 AC) / 文件范围 / 验证命令。
> 事实源：`specify/spec.md` F-10 / AC-42~AC-48 + `specify/integration-test.md` IP-19/IT-19；契约已冻结于批次 `20261202_device-info-align-02`。
> **范围边界**：仅 mobile 子工程展示层；server / embedded2 / 协议 / DB 零改动、零 DDL、零 vp-config。
> **跨工程基线**：mobile `AGENTS.md` 无「跨工程基线」小节，按 I-5 只核对工程特有条款；红线见各任务「不变量」（零色值字面量、零文案字面量、页面事件直调语义函数、端口隔离）。

## 20261202_device-info-align 我的设备界面按原型补齐信息展示
本需求目标：详情屏按原型补齐设备卡（头像/在线/电量条/充电状态词）/ OTA 信息卡 / 七行信息卡 / 保留解绑，充电文本仅状态词无容量
本需求独立验证：`pnpm jest __tests__/device __tests__/it/DeviceInfoDisplayIT.test.tsx -q` 全绿 + `npx tsc --noEmit` 零新增错误 + `pnpm web:build` 通过

- [x] T25 [P] 新增文案键（zh/en）与 `device.detail.*` 键集登记：battery.unknown / charging（仅「充电中」）/ not_charging（仅「未充电」）/ ota.title / ota.desc / ota.notice / info.name / info.btname（蓝牙名称；键名避让 IP-8 蓝牙禁词红线）/ info.wifi / info.model / info.firmware / info.id / devmode / unknown
  - 输入: UI-CHA-05/07 文案键清单（充电文本无容量）；输出: i18n schema 键集 + zh/en 两译文齐备；不变量: 零文案字面量落页面、既有 device.* 键零改动、zh/en 键集一一对应；验收点: ↔ AC-42（充电文本无容量）、AC-48（零文案字面量）；文件范围: 允许 `xiaozhi-esp32-mobile/src/moecat/device/i18n-entries.ts`、`src/moecat/i18n/schema.ts`、`src/moecat/i18n/locales/zh.ts`、`src/moecat/i18n/locales/en.ts`；禁止改其它组件 i18n；验证命令: `cd xiaozhi-esp32-mobile && npx tsc --noEmit`
  - 依赖: 无
- [x] T26 [P] 新增 `device.info.avatar` 头像资源登记：复制原型 `ai-hero.jpg` 为移动端资源并在 `assets/registry.entries.ts` 用 ESM import 登记（owner=20261202_device-info-align）
  - 输入: DEC-2 裁定（专属登记项，不复用 home.hero）；输出: 资源文件 + 一条 registerAsset 登记行；不变量: 零硬编码图片路径、复用既有 ESM import 口径、不触碰 home/ai 资源登记行；验收点: ↔ AC-43（资源登记项存在）；文件范围: 允许 `xiaozhi-esp32-mobile/src/assets/images/device/`（新增图片）、`src/moecat/assets/registry.entries.ts`（追加一行）；禁止改其它登记行；验证命令: `cd xiaozhi-esp32-mobile && npx tsc --noEmit`
  - 依赖: 无
- [x] T27 单元测试先红：按 AC-42~AC-48 在 `src/moecat/device/__tests__/` 对应用例文件新增带 AC 号的测试方法（测试名含 `AC-42`…`AC-48`），覆盖电量/在线/充电字段与边界、头像登记、七行行序、OTA 版本与无升级按钮、无恢复出厂、既有交互零回退、零字面量；先跑确认失败
  - 输入: F-10 AC 判定句 + IT-19 断言分组；输出: 失败态单测（红）；不变量: 断言到文本值/行序/节点数层，不用浅断言；一条用例一个失败原因；测试名带 AC 号可 grep；验收点: ↔ AC-42~AC-48（先红）；文件范围: 允许 `xiaozhi-esp32-mobile/src/moecat/device/__tests__/DeviceDetail.test.tsx`（新增或扩展）、`__tests__/` 镜像目录；禁止改生产码；验证命令: `cd xiaozhi-esp32-mobile && pnpm jest src/moecat/device/__tests__/DeviceDetail.test.tsx -q`（期望红）
  - 依赖: 无（TDD 先红，与 T25/T26 文件不重叠）
- [x] T28 IT-19 集成测试先红：`__tests__/it/DeviceInfoDisplayIT.test.tsx` 六组断言（经 Comm(sim) 真推送帧注入分区 → DeviceDetail 渲染），覆盖分区字段到达/未知态/七行双源拼接/OTA 无升级按钮/无恢复出厂/既有交互零回退；先跑确认失败
  - 输入: integration-test.md IP-19/IT-19 断言；输出: 失败态 IT（红）；不变量: 真装配 Store→Comm(sim)→Navigator→DeviceDetailScreen，帧经真实通道注入、不直写分区、不桩掉 store；验收点: ↔ IP-19 / IT-19（先红）；文件范围: 允许 `xiaozhi-esp32-mobile/__tests__/it/DeviceInfoDisplayIT.test.tsx`；禁止改生产码与既有 IT；验证命令: `cd xiaozhi-esp32-mobile && pnpm jest __tests__/it/DeviceInfoDisplayIT.test.tsx -q`（期望红）
  - 依赖: 无（TDD 先红）
- [x] T29 实现 `DeviceDetailScreen.tsx` 四块展示（转绿）：设备卡（头像 Image + 名称 + 在线徽标 + 电量进度条/百分比 + 充电文本仅状态词）、OTA 信息卡（版本/说明/提示，无升级按钮）、七行信息卡（名称/蓝牙/Wi-Fi/型号/固件/ID/开发者模式→DevMode）、底部解绑保留；读取机制层 `device` 分区既有字段（online/battery/charging/model/version/mac）只读、零新增字段、零请求
  - 输入: T25 文案键 + T26 头像资源 + F-10 设计；输出: 按原型补齐的详情屏；不变量: 既有切换按钮/名称编辑/解绑/唤醒词角色只读零回退（AC-47）；充电文本仅「充电中/未充电」无容量（AC-42）；蓝牙/Wi-Fi 无数据源显示未知态不写死演示值（AC-44）；零色值字面量、零文案字面量；本组件对 `device` 分区写入数 0；验收点: ↔ AC-42~AC-48 + IT-19（六组断言转绿）；文件范围: 允许 `xiaozhi-esp32-mobile/src/moecat/device/DeviceDetailScreen.tsx`；禁止改其它屏/机制层/服务端；验证命令: `cd xiaozhi-esp32-mobile && pnpm jest src/moecat/device/__tests__/DeviceDetail.test.tsx __tests__/it/DeviceInfoDisplayIT.test.tsx -q && npx tsc --noEmit && pnpm web:build`
  - 依赖: T25, T26, T27, T28
- [x] T30 回填 IT-19 测试类 + 完工自检：在 `integration-test.md` IT-19 回填实际测试类路径，跑 device 单测 + IT 全绿、`npx tsc --noEmit` 与 `pnpm web:build` 通过，阶段 C 证据快照落 review/
  - 输入: T29 实现 + T27/T28 测试；输出: 全绿证据 + IT 回填 + 变更桥状态 done；不变量: 既有 IT 零回归、不弱化断言、测试类真实存在；验收点: ↔ IP-19/IT-19 + AC-42~48 全覆盖；文件范围: 允许 `specs/specs/moecat-device/specify/integration-test.md`、`specs/specs/moecat-device/review/`；禁止改 spec 契约正文；验证命令: `cd xiaozhi-esp32-mobile && pnpm jest __tests__ -q && npx tsc --noEmit && pnpm web:build`
  - 依赖: T29

可并行组：{T25, T26, T27, T28}（文件范围互不重叠）；依赖顺序：T25, T26, T27, T28 → T29 → T30
批次排布：批1 = T25/T26/T27/T28 并行（地基 + 测试先红）→ 批2 = T29 实现转绿 → 批3 = T30 回填与自检

## 20261202_device-info-align 第二轮（原型全保真 + 升级/恢复出厂，batchId -03）
本需求目标：详情屏第二版 + App 侧两链路 + 服务端三接口/命令下发/版本落库。
本需求独立验证：jest + IT-19/IT-20 + server pytest 全绿、tsc 与 web build 通过。
- [x] T31 [P] 单测先红：AC-44/45/46/49~55 派生（名带 AC 号）落 `xiaozhi-esp32-mobile/src/moecat/device/__tests__/`；验收点↔AC-44~55；文件范围仅该目录；验证命令 jest 定向（失败）。
- [x] T32 [P] IT-20 先红：`__tests__/it/DeviceMaintenanceIT.test.tsx`（≥15 断言，真装配 sim 通道+分区）；验收点↔IP-20/IT-20；验证命令 jest 定向（失败）。
- [x] T33 [P] 文案键：`src/moecat/device/i18n-entries.ts`+`locales/{zh,en}.ts` 补第二轮 10 键、退役废止键；验收点↔AC-48；验证命令 tsc+grep。
- [x] T34 接口封装：`src/moecat/device/api.ts` 新增 `getDeviceFirmware/triggerDeviceUpgrade/factoryResetDevice`（统一响应体，S-4.1~3）；验收点↔AC-52/53/55；验证命令 jest+tsc。
- [x] T35 详情屏第二版 UI：`DeviceDetailScreen.tsx` 信息卡六行+次要分组+OTA 立即升级按钮（无新版禁用）+底部并列恢复出厂/解绑+名称行箭头+Wi-Fi 更换占位；硬件卡/卡头/蓝牙行/角色编辑图标零节点；验收点↔AC-44/45/46/49/50/51；依赖 T33；验证命令 jest+tsc+build。
- [x] T36 维护交互：升级触发→进行态→订阅 `device` 分区 upgrade 字段终态（success 重查/failed 回弹）+10 分钟兜底；恢复出厂二次确认→恰一次调用→受理提示；验收点↔AC-52~55；依赖 T34/T35/moecat-app/T47；验证命令 jest+IT-20。
- [x] T37 回填 IT-20 类名+完工自检：单测+IT 全绿、tsc+web build；依赖 T31~T36；验证命令全量。
- [x] T38 [P] 服务端迁移地基：`sql/migrations/V20261203100000__add_devices_model_firmware_version.sql`（两可空 ALTER）+`sql/schema.sql`+`core/user/models.py` Device 两列；禁 Python 手工 DDL/create_all；验收点↔DM-1；文件范围仅三文件；验证命令迁移 pytest 临时库。
- [x] T39 [P] 服务端单测先红：`tests/test_device_maintenance.py`（S-4.1~3 响应体/错误码/归属/下发/转发+OTA POST 落库，名带 AC 号）先跑失败；验收点↔AC-52/53/55；验证命令 pytest 临时库+空闲端口。
- [x] T40 服务端实现：`core/user/device_maintenance_handler.py`+`core/http_server.py` 路由（含 OPTIONS）+`core/api/ota_handler.py` 落库+future/timeout 下发+上行帧转 App `ota` 推送；验收点↔API-CHA-09；依赖 T38/T39；验证命令 pytest 定向。
- [x] T41 服务端回填+全绿：pytest 全量+生产路由表回归断言；依赖 T40；验证命令 pytest。
依赖顺序：T31/T32/T33/T38/T39→T34/T35→T36→T37；T38/T39→T40→T41。可并行组：{T31,T32,T33,T38,T39}。
