# 快速验证：moecat-home（命令唯一落点）

> 子工程：`xiaozhi-esp32-mobile` + `xiaozhi-esp32-server` + `xiaozhi-esp32-embedded2`。本份是本组件**执行命令唯一落点**（spec 与 tasks 不双写命令）；机制层命令单点在其组件 `quickstart.md`，本份只列本组件增量，各子工程命令在各自工程根目录执行。
> 前置：工程根目录执行；依赖已安装（`npm install`）；Node ≥ 22.11。状态：**已冻结**（2026-11-06 CHK/DEC 全部答复回写——低电量阈值常量 20%、事件条容量 5 条、时间格式 `HH:MM`、`imu{action?}`/`touch{}` 载荷、mood 初值 100 均为定稿值）。

## 1. 命令总表

| 用途 | 命令 | 说明 |
|---|---|---|
| 全量单测 | `npm test -- src/moecat/home` | AC 派生单测（测试名带 AC 号，`grep 'AC-9'` 可定位） |
| 集成测试 | `npx jest --testPathPattern='MoeCatHome' --runInBand` | IT-1~IT-5（本组件五类，§2；IT-5 跨端三段见 §5） |
| 类型检查 | `npx tsc --noEmit` | 三端同码契约 |
| Lint | `npm run lint` | 工程既有 ESLint 配置 |
| 开发预览 | `npm run web` | Web 端目验（P-1~P-3 手验载体） |
| server 单测 | `python -m pytest tests/test_moecat_home_state.py -q` | 在 `xiaozhi-esp32-server/` 执行（AC-30~AC-34）；迁移状态 `python -m core.db_migrate` |
| embedded2 构建 | `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh' && idf.py set-target esp32s3 && idf.py build` | 在 `xiaozhi-esp32-embedded2/` 执行；勿另建 `build_*` 目录 |
| embedded2 QEMU 抓帧 | `./gen_qemu_flash.sh` + 复用镜像启动，抓 `device_state`/`device_event` | **AI 自验端口避开用户 5555/5557，用 5590–5599 段**（AC-29~AC-31） |

## 2. 集成测试起手

- IT 文件：`__tests__/it/MoeCatHomeScreenIT.test.tsx`（IT-1）/ `MoeCatHomeFrameIT.test.tsx`（IT-2）/ `MoeCatHomeInteractIT.test.tsx`（IT-3）/ `MoeCatHomeOfflineIT.test.tsx`（IT-4）/ `MoeCatHomeDeviceStateIT`（IT-5，跨端三段：server pytest + embedded2 QEMU 抓帧 + mobile jest，见 §5）；用例名带 `IP-n`，断言注明 AC 号（设计见 `integration-test.md`）。
- 装配纪律：真渲染机制层完整装配链（Store → Gate → Comm(`sim`) → Navigator → HomeScreen）；帧经真实推送通道注入；**测试不得直写 `device`/`home` 分区喂值**（违反者结论无效）。

## 3. 静态扫描（自动判据）

| # | 断言 | 命令要点 | 期望 | 豁免 | 回链 |
|---|---|---|---|---|---|
| S-1 | 本组件页面内用户可见文案字面量 0 | 扫 `src/moecat/home/` 内中文字符（`[\u4e00-\u9fa5]`） | 命中 0 | 无（本组件不含取值表文件） | AC-5/AC-21（与机制层 AC-37 同一套扫描口径） |
| S-2 | 本组件内色值字面量 0 | 扫 `src/moecat/home/` 内 `#RRGGBB`/`rgba(` | 命中 0 | 无（取值表在机制层 `theme/values.ts`，不在扫描面） | AC-5/AC-11（INV-3） |
| S-3 | 页面零帧/通道字面量 | 扫 `src/moecat/home/` 页面文件（`*.tsx`，`mood.ts`/`events.ts`/`slices.ts` 豁免）内 `t:'evt'`、`{t:`、`PushFrame`、`'net'`、`'sim'`、`createChannel`、`WebSocket`、`fetch` | 命中 0（`events.ts` 属登记/装配侧允许 `subscribe`，不在页面扫描集） | `mood.ts` / `events.ts` / `slices.ts`（登记/装配侧，DEC-3） | AC-18/INV-4 |
| S-4 | 页面零设备分区直写 | 扫 `src/moecat/home/` 内 `store.write('device'` 与 `useStoreApi().write('device'` | 命中 0（`home` 分区写入只允许 `events.ts` 一处，静态计数 1） | `events.ts`（owner 写入单点，DEC-3） | AC-15（INV-1） |
| S-5 | 页面零资源路径字面量 | 扫 `src/moecat/home/` 内资源路径字面量（机制层权威口径，moecat-app quickstart §3 S-2：`require(['"][^'"]*\.(jpg\|png)` 及 `.png`/`.jpg` URI 字面量） | 命中 0 | `import { asset } from '../assets/registry'` 访问器行与 `import '../assets/registry.entries'` 登记处加载行（模块引用非资源路径字面量；2026-11-06 实现期对齐） | AC-5（机制层 AC-15 落地） |
| S-6 | 互动提示文字零点击事件 | 扫 `src/moecat/home/InteractHint.tsx` 内 `onPress`、`onPressIn`、`onPressOut`、`onLongPress`、`Pressable`、`Touchable`、`Button`、`request(` | 命中 0（该文案为纯 `Text`，引导用户触摸**终端设备**） | 无 | AC-13/AC-14 |

- 豁免清单为**定稿口径**：机制层文件（`registry.entries.ts` / `locales/*.ts` / `values.ts`）不在本组件扫描面（其豁免归机制层 S 系列命令）。

## 4. 手验（⑥ UAT 前冒烟，`npm run web`）

- **P-1 首屏冒烟**：Web 端启动 → 登录守卫通过（机制层装配）→ **台账为空（未绑定）**：首屏自动跳 `DeviceRegister`（底部导航「我的」选中），无白屏、无控制台未捕获异常；**台账非空（已绑定）**：首屏停留 `Main`，五区齐备、数值未知态（`--`/未连接），不再呈现「添加设备」入口。
- **P-1b 注册闭环冒烟**：在 `DeviceRegister` 注册一台设备 → 台账写入 → 回到首页停留 `Main`（不再被弹走）、各区块正常呈现。
- **P-2 帧驱动冒烟**：dev 手段向通道注入 `state` 帧（`online:true, battery:85, charging:false, mood:95, bound:true`）→ 状态条 / 心情卡（超开心档）同步更新（不再有「绑定入口消失」，该入口已移除）；注入 `touch` 帧 → 事件条出现条目；注入非法事件名帧 → 界面无变化、控制台出现忽略计数日志。
- **P-3 提示文字与离线冒烟**：确认「轻触我，和我互动吧」为纯文本、点它无任何反应与请求；注入 `touch` 帧 + `state(mood)` 帧（模拟用户**触摸终端设备**）→ 事件条新增触摸条目、心情卡更新；注入 `online:false` → 离线形态 + 底部导航保持；点重新配网 → 到 `Pair2`（未交付时占位骨架）；注入 `online:true` → 回常规形态、流水保留。

## 5. IT 类名与落点清单

| IT | 文件 | IP | 覆盖 AC |
|---|---|---|---|
| `MoeCatHomeScreenIT` | `__tests__/it/MoeCatHomeScreenIT.test.tsx` | IP-1 | AC-1, AC-4, AC-6, AC-17, AC-18 |
| `MoeCatHomeFrameIT` | `__tests__/it/MoeCatHomeFrameIT.test.tsx` | IP-2 | AC-2, AC-3, AC-8, AC-10, AC-19, AC-20, AC-24 |
| `MoeCatHomeInteractIT` | `__tests__/it/MoeCatHomeInteractIT.test.tsx` | IP-3（提示零交互 + 触摸终端上报） | AC-13, AC-14, AC-15, AC-16 |
| `MoeCatHomeOfflineIT` | `__tests__/it/MoeCatHomeOfflineIT.test.tsx` | IP-4 | AC-25, AC-26, AC-27, AC-28 |
| `MoeCatHomeDeviceStateIT`（跨端） | server `tests/` + embedded2 `test/<module>/` + mobile `__tests__/it/` 三段 | IP-5 | AC-29, AC-30, AC-31, AC-32, AC-33, AC-34, AC-35 |

## 6. 变更记录

- `20261102_moecat-home` 首轮建立（2026-11-05）：§1 命令总表 / §2 IT 起手 / §3 静态扫描 S-1~S-5 / §4 手验 P-1~P-3 / §5 IT 清单（受影响 AC-1~AC-28）。
- `20261102_moecat-home` 第 2 轮用户纠偏（2026-11-05）：§3 新增 S-6（互动提示零点击事件扫描）、S-3 回链去掉 AC-13；§4 P-3 由「点互动按钮」改为「确认纯文本不可点 + 注入 touch/state 帧模拟触摸终端」；§5 IP-3 口径同步（受影响 AC-13, AC-14, AC-16）。
- `20261102_moecat-home` 第 3 轮（2026-11-05，用户拍板「按 B 落盘」）：头部改三子工程；§1 命令总表增 server pytest / embedded2 `idf.py build` / QEMU 抓帧三行（含 5590–5599 端口纪律）；§5 增 IT-5 跨端清单（受影响 AC-29~AC-35）。
- `20261102_moecat-home` 契约冻结（2026-11-06）：头部状态改已冻结，S 系扫描的常量口径定稿——低电量阈值 20%（S 系引用 AC-27）、事件条容量 5 / `HH:MM`（AC-19/AC-20）、`imu{action?}`/`touch{}`（AC-22）。
- `20261102_moecat-home` 实现期对齐（2026-11-06，阶段 B）：S-5 扫描口径校准为机制层权威正则（moecat-app S-2），并豁免 `asset` 访问器与登记处加载两类模块 import 行（模块引用 ≠ 资源路径字面量；归因：本份原命令要点过宽，非需求变化，不登记 feedback）。
- `20261102_moecat-home` 第 5 轮（2026-11-07，用户裁定「进入首页未绑定自动进入设备绑定界面」）：§4 P-1 首屏冒烟由「未绑定入口呈现」改为分「台账为空→自动跳 `DeviceRegister`」与「台账非空→停留 `Main`」两条，新增 P-1b 注册闭环冒烟，P-2 去掉「绑定入口消失」断言；受影响 AC-6/AC-7/AC-8 改写。
