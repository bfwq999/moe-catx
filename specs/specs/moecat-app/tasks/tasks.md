# 任务清单：moecat-app（在途）

> 来源：`specify/` 契约已冻结（2026-11-04 第 12 轮定稿，`data-model.md`/`xiaozhi-esp32-mobile-api.md`/`xiaozhi-esp32-server-api.md`/`integration-test.md` 四份冻结、集成点矩阵缺口 0）。按需求 ID 分节；T-n 组件内唯一、跨需求递增。测试任务排在对应实现任务之前（先写、跑失败，实现后转通过）；单测落 `xiaozhi-esp32-mobile/__tests__/moecat/`（工程惯例：根级 `__tests__/`，复用 `__tests__/helpers/test-utils.ts`）、集成测试落 `__tests__/it/`（quickstart §2 同源）。
> 执行批次（I-8.3 ① 限任务数）：**批次 1** = T1~T13（依赖 + store/theme/launch/assets/comm/i18n 机制簇）；**批次 2** = T14~T21（nav/根入口/字体/集成测试/扫描/AGENTS.md）；**批次 3** = T22~T27（auth 簇）；**批次 4** = T28~T30（i18n IT 与手验收口）。

## 20261102_moecat-shell Moe-Cat 移动端应用机制层

本需求目标：交付 Moe-Cat 外壳机制地基——4 主入口独立栈导航（react-navigation v7）+ 统一状态中心 + 启动守卫链 + 非对称双通道通信（统一请求封装/统一响应体/下行 WS 推送帧）+ 主题令牌与资源注册表 + 多语言机制 + 根入口替换（旧入口已于 2026-11-14 物理删除收口）+ 多语言机制（F-8 机制部分，含 i18next 接线）。
本需求独立验证：`cd xiaozhi-esp32-mobile && npm test && npx tsc --noEmit && npm run lint && npx jest --testPathPattern='__tests__/it/' --runInBand`（IT-1~IT-8 全绿）+ quickstart §3 S-1~S-7 命中 0 + §4 P-1~P-6 手验。

- [x] T1 [P] 安装新增依赖并锁定版本
  - 输入: design.md §2 新增依赖行（registry 已核版本）；输出: `package.json` + `package-lock.json` 更新且 `npm install` 通过；不变量: 不改动既有 8 项依赖的版本；验收点: ↔ design.md §2；文件范围: 允许 `xiaozhi-esp32-mobile/package.json`、`package-lock.json`，禁止其它文件；验证命令: `cd xiaozhi-esp32-mobile && npm install && npx tsc --noEmit`
  - 依赖: 无
- [x] T2 [P] 单元测试：主题令牌机制（先写、跑失败）
  - 输入: data-model.md §5 键集表（语义色 10+1、渐变 2、字体族 2、圆角 4 档、间距 5 档、字号 5 档）；输出: `__tests__/moecat/theme.test.ts`；不变量: 用例只经公开导出断言、不改机制文件；验收点: ↔ AC-10（键集完整且机制文件零色值字面量）、AC-11（改 values 即整屏变）、AC-12（扫描豁免仅 values.ts）；文件范围: 允许 `__tests__/moecat/theme.test.ts`；验证命令: `npx jest __tests__/moecat/theme.test.ts`（先 FAIL）
  - 依赖: T1
- [x] T3 主题令牌机制实现（schema/values/tokens 分离，无兼容别名层）
  - 输入: data-model.md §5（键集）、ui.md §2（消费映射）、DEC-4（就地改值：`values.ts` 承载 Moe-Cat 暗色取值集，键名沿用并扩展 panel/line/accent/ok/warn/err/gradientNav/gradientPrimary/fontDisplay/fontBody）；输出: `src/moecat/theme/{schema,values,tokens}.ts`；不变量: schema.ts/tokens.ts 零色值字面量（AC-10/AC-12）、取值全部来自唯一取值表（AC-11）；验收点: ↔ AC-10, AC-11, AC-12；文件范围: 允许上述三文件，禁止页面文件；验证命令: `npx jest __tests__/moecat/theme.test.ts`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T1, T2
- [x] T4 [P] 单元测试：统一状态中心（先写、跑失败）
  - 输入: data-model.md §2（StoreSliceDef persist 三取值位 `'none'|'async'|'custom'`、read 跨分区只读视图、write owner 归属与未注册拒绝、同 tick 合并一次通知）；输出: `__tests__/moecat/store.test.tsx`；验收点: ↔ AC-20（逐字段增量）、AC-27（读写订阅/同 tick 一次通知）、AC-28（隔离/未注册拒绝/零分区可初始化）、AC-31（零登记启动）；文件范围: 允许 `__tests__/moecat/store.test.tsx`；验证命令: `npx jest __tests__/moecat/store.test.tsx`（先 FAIL）
  - 依赖: T1
- [x] T5 统一状态中心实现
  - 输入: data-model.md §2、api.md API-2；输出: `src/moecat/store/{types,store,MoeCatStoreProvider,slices}.ts(x)`（slices.ts 为空登记表）；不变量: 未注册读抛领域错误并留记录、写未注册拒绝、重复注册报错（fail fast）、同 tick 多写合并一次通知、机制层零内置分区、不落盘；验收点: ↔ AC-20, AC-21, AC-27, AC-28, AC-31；文件范围: 允许 `src/moecat/store/`；验证命令: `npx jest __tests__/moecat/store.test.tsx`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T1, T4
- [x] T6 [P] 单元测试：启动守卫链（先写、跑失败）
  - 输入: data-model.md §6、api.md API-7（含 DEC-15 订阅重求值）；输出: `__tests__/moecat/launch.test.tsx`；验收点: ↔ AC-24（零守卫直进）、AC-29（按 order 求值/未通过只渲染 fallback/抛错按未通过）；文件范围: 允许 `__tests__/moecat/launch.test.tsx`；验证命令: `npx jest __tests__/moecat/launch.test.tsx`（先 FAIL）
  - 依赖: T1
- [x] T7 启动守卫链实现（含订阅重求值）
  - 输入: data-model.md §6、api.md API-7、design.md §1.4（DEC-15 已定稿：LaunchGate 订阅 evaluate 读过的分区，写入即按 order 重求值）；输出: `src/moecat/launch/{types,guards,LaunchGate}.tsx/ts`（guards.ts 空登记表）；不变量: 守卫只读状态中心、不发网络、不自行挂载导航容器；求值抛错按未通过并留记录；零守卫直进；重求值不新增对外接口；验收点: ↔ AC-24, AC-29；文件范围: 允许 `src/moecat/launch/`；验证命令: `npx jest __tests__/moecat/launch.test.tsx`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T1, T5, T6
- [x] T8 [P] 单元测试：资源注册表（先写、跑失败）
  - 输入: data-model.md §4、api.md API-5；输出: `__tests__/moecat/assets.test.ts`；验收点: ↔ AC-14（登记可取/缺项占位/零登记启动）、AC-15（路径字面量单点）；文件范围: 允许 `__tests__/moecat/assets.test.ts`；验证命令: `npx jest __tests__/moecat/assets.test.ts`（先 FAIL）
  - 依赖: T1
- [x] T9 资源注册表实现
  - 输入: data-model.md §4、api.md API-5、DEC-5（登记处 ESM import 优先、require 回落、平台变体仅兜底且仅限登记层）；输出: `src/moecat/assets/{types,registry,registry.entries}.ts`（entries 空登记）；不变量: 缺项占位不抛异常、重复登记覆盖 + warn、机制文件零资源路径字面量；验收点: ↔ AC-14, AC-15, AC-16；文件范围: 允许 `src/moecat/assets/`；验证命令: `npx jest __tests__/moecat/assets.test.ts`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T1, T8
- [x] T10 [P] 单元测试：通信层（统一请求封装 + 双通道 + 帧，先写、跑失败）
  - 输入: data-model.md §3（§3.1 帧/§3.2 封装/§3.3 push/§3.4 装配/§3.7 统一响应体）、api.md API-1/API-9；输出: `__tests__/moecat/comm.test.tsx`（内存假 socket + fetch 桩，不接真实网络）；验收点: ↔ AC-17（实际参数透传）、AC-18（120ms 防抖共享应答）、AC-22（逐帧忽略计数）、AC-23（sim 零网络）、AC-32（超时失败态/心跳退避）、AC-35（帧单点编解码）、AC-41（统一响应体/永不 reject/解包单点）；文件范围: 允许 `__tests__/moecat/comm.test.tsx`；验证命令: `npx jest __tests__/moecat/comm.test.tsx`（先 FAIL）
  - 依赖: T1
- [x] T11 通信层实现
  - 输入: data-model.md §3 全部、api.md API-1/3/6/8/9/10、DEC-8（两通道全实现）、CHK-17（不设请求登记表）、CHK-18（纯下行业务帧 + 控制帧 t:'auth'/t:'ping'）；输出: `src/moecat/comm/{types,registry,frame,comm,MoeCatCommProvider}.ts(x)` + `src/moecat/comm/channel/{request,push,sim,index}.ts`；不变量: 网络只在此目录（AC-23）、目的地址只有服务端（AC-34，装配参数注入 INV-8）、帧编解码单点 frame.ts、响应体解包单点 comm.ts、无 'poll' 档位、默认装配 sim、页面拿不到通道对象；验收点: ↔ AC-17~AC-23, AC-30, AC-32, AC-34, AC-35, AC-41；文件范围: 允许 `src/moecat/comm/`；验证命令: `npx jest __tests__/moecat/comm.test.tsx`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T1, T5, T10
- [x] T12 [P] 单元测试：多语言机制（先写、跑失败）
  - 输入: data-model.md §8（键集/取值表/语言分区/回落链）、api.md API-11、DEC-10/11/12 定稿；输出: `__tests__/moecat/i18n.test.tsx`（测试在自身登记处注册语言分区与两语种取值表）；验收点: ↔ AC-37（键集零文案字面量/统一入口）、AC-38（切换即生效无半新半旧）、AC-39（三级回落可观察/键名兜底）、AC-40（语言状态单一真源/零预置）；文件范围: 允许 `__tests__/moecat/i18n.test.tsx`；验证命令: `npx jest __tests__/moecat/i18n.test.tsx`（先 FAIL）
  - 依赖: T1
- [x] T13 多语言机制实现（i18next 接线）
  - 输入: api.md API-11、data-model.md §8、design.md §1.2 结论 12（DEC-10 已定稿：`i18next`+`react-i18next`，`detection`/后端插件显式禁用，语言只经 setLanguage 写入；DEC-11：默认语种常量 `zh`、装配可配；DEC-12：点分键 + 按语种分文件 + `Record<MoeCatTextKey,string>` 全量必填）；输出: `src/moecat/i18n/{schema,index}.ts` + `src/moecat/i18n/locales/`（空目录，本条零语种文件）+ 依赖 `i18next`/`react-i18next`（随 T1 安装）；不变量: 机制层零内置语种/零文案条目（AC-40）、语言分区唯一真源（切换不发请求不发帧）、插值缺参保留占位原文、未登记语种拒绝并回落默认语种；验收点: ↔ AC-37, AC-38, AC-39, AC-40；文件范围: 允许 `src/moecat/i18n/` 与 `package.json`（仅追加 i18next 两包）；验证命令: `npx jest __tests__/moecat/i18n.test.tsx`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T1, T5, T12
- [x] T14 [P] 单元测试：占位骨架与 Android 返回键（先写、跑失败）
  - 输入: spec.md AC-33（CHK-1 定稿：非首页回首页、首页退出应用）、ui.md §1.3 占位骨架口径；输出: `__tests__/moecat/placeholder.test.tsx`；验收点: ↔ AC-33（Android 平台取值下断言返回行为）、AC-2/AC-6（占位不空白不崩溃）；文件范围: 允许 `__tests__/moecat/placeholder.test.tsx`；验证命令: `npx jest __tests__/moecat/placeholder.test.tsx`（先 FAIL）
  - 依赖: T1
- [x] T15 占位主页面与返回键实现
  - 输入: ui.md §1.3（占位骨架：屏名 + owner + 设备分区摘要 + 返回控件）、AC-33 口径；输出: `src/moecat/screens/PlaceholderMain.tsx` + BackHandler 注册（Android，非首页 goBack 回首页、首页触发退出回调）；不变量: 页面零帧/通道字面量、零色值字面量、摘要只读设备分区；验收点: ↔ AC-2, AC-6, AC-33；文件范围: 允许 `src/moecat/screens/`；验证命令: `npx jest __tests__/moecat/placeholder.test.tsx`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T3, T5, T14
- [x] T16 [P] 单元测试：导航注册表与根装配（先写、跑失败）
  - 输入: data-model.md §7（22 屏拓扑）、api.md API-4、ui.md §1.1/§1.2；输出: `__tests__/moecat/nav.test.tsx`；验收点: ↔ AC-1（四入口与选中态）、AC-2（切换）、AC-3（独立栈保持）、AC-4（导航呈现范围 5 屏）、AC-6~AC-8（子页与返回）、AC-24/AC-26（根入口唯一性）；文件范围: 允许 `__tests__/moecat/nav.test.tsx`；验证命令: `npx jest __tests__/moecat/nav.test.tsx`（先 FAIL）
  - 依赖: T1
- [x] T17 导航骨架与根入口替换实现
  - 输入: data-model.md §7、api.md API-4、ui.md §1.1~§1.3、design.md §3 目录树（DEC-6 域目录）、DEC-1（react-navigation v7：NavigationContainer + bottom-tabs 自绘 tabBar + native-stack）；输出: `src/moecat/nav/{registry,MoeCatApp,MoeCatTabBar,PlaceholderScreen,index}.ts(x)` + `src/moecat/index.ts` + `App.tsx` 改为渲染 `<MoeCatApp />`；不变量: 22 行注册表与 §7 逐行一致（Login tab=null 不入栈）、未交付屏 component=null→占位、旧入口按 AC-25 擦除口径处置（2026-11-14 收口：已物理删除、不得回流）、跨栈入口只归一个栈、页面不感知通道；验收点: ↔ AC-1~AC-9, AC-24~AC-26, AC-29；文件范围: 允许 `src/moecat/nav/`、`src/moecat/index.ts`、`App.tsx`；验证命令: `npx jest __tests__/moecat/nav.test.tsx`（转 PASS）+ `npm test`（既有用例不降）+ `npx tsc --noEmit`
  - 依赖: T5, T7, T11, T13, T15, T16
- [x] T18 字体资源落地（Fredoka 本地化）
  - 输入: DEC-3 定稿（候选 B：仅本地化 Fredoka 拉丁显示体，中文用平台系统字体）、ui.md §2 fontDisplay 消费行；输出: Fredoka 字体文件入 `src/assets/fonts/`（获取方式：`@fontsource/fredoka` 包内文件或 Google Fonts 下载，二选一以可获取者为准）+ 原生字体注册（`react-native.config.js` assets + 平台链接）+ Web `@font-face`（`index.html` 或 web 入口样式）+ `theme/values.ts` 的 `fontDisplay` 指向注册名；不变量: 不改 android/ios 生成代码（经 RN 配置链接）、字体缺失回落系统字体不崩溃（AC-13）；验收点: ↔ AC-13；文件范围: 允许 `src/assets/fonts/`、`react-native.config.js`、`index.html`、`src/moecat/theme/values.ts`（仅字体两键）；验证命令: `npx jest __tests__/moecat/theme.test.ts` + `npx tsc --noEmit` + `npm run web:build`（Web 产物含字体）
  - 依赖: T1, T3
- [x] T19 集成测试 IT-1~IT-8 落地
  - 输入: integration-test.md IP-1~IP-8 五行要素与断言组；输出: `__tests__/it/{MoeCatNavIT,MoeCatCommIT,MoeCatAssetsIT,MoeCatThemeIT,MoeCatChannelSwapIT,MoeCatEntryIT,MoeCatStoreIT,MoeCatChannelIT}.test.tsx`；不变量: 真实装配不桩关键容器（各 IT 装配同构声明）、用例名带 IP-n/AC 号、fetch/WebSocket spy 断言零真实网络；验收点: ↔ IP-1~IP-8 / IT-1~IT-8；文件范围: 允许 `__tests__/it/`（上述 8 文件）；验证命令: `npx jest --testPathPattern='__tests__/it/' --runInBand`（8 类全绿）
  - 依赖: T3, T5, T7, T9, T11, T15, T17
- [x] T20 静态扫描与全量自动判据收口
  - 输入: quickstart.md §2（1~6 行）/§3（S-1~S-7）；输出: 全部命令跑通的证据记录（交付报告用）；不变量: 扫描命中数 0（S-1~S-7）、旧用例通过数不降、覆盖率地板不击穿；验收点: ↔ AC-12/15/19/30/34/35/36/37/40 机判面 + SC-4；文件范围: 只读 + 必要的违规修正（修正回各任务文件范围）；验证命令: `npm test && npx tsc --noEmit && npm run lint && npm run test:coverage && npx jest --testPathPattern='__tests__/it/' --runInBand`
  - 依赖: T17, T18, T19
- [x] T21 mobile `AGENTS.md` 工程事实回写（DEC-7）
  - 输入: design.md §3/§4（DEC-7 已定稿：随本需求同批回写）；输出: `xiaozhi-esp32-mobile/AGENTS.md` 更新——技术栈段（react-navigation v7/新增依赖）、目录结构段（`src/moecat/` 域目录树）、注册点改为「在 `src/moecat/nav/registry.ts` 登记」、颜色引用改为「经 `src/moecat/theme/values.ts` 单一取值表」、网络分层改为「Moe-Cat 域内网络只在 `src/moecat/comm/`（统一请求封装 + 通道实现），页面事件处理器直接调统一封装」（旧入口相关段落已于 2026-11-14 随物理删除收口清除）、失效的 `.speckit/constitution.md` 引用改为现行流程口径；不变量: 只写工程特有事实、不改设备侧/服务端口径、不建独立宪法文件；验收点: ↔ design.md §4「口径需回写」两行；文件范围: 允许 `xiaozhi-esp32-mobile/AGENTS.md`；验证命令: 人工核对（无命令）
  - 依赖: T17
- [ ] T22 手验 quickstart §4 P-1~P-6 与 P-1′（人工）
  - 输入: quickstart.md §4 第 1~8 步；输出: 手验记录（报告用）；验收点: ↔ AC-1~AC-9/AC-11/AC-14/AC-23/AC-27/AC-34/AC-35/AC-41/AC-36 目视面；文件范围: 无（临时守卫注册验完即撤，不入交付代码）；验证命令: `npm run web`（人工 5 分钟）
  - 依赖: T20

## 20261103_moecat-auth 登录界面与本地登录会话（〔2026-11-06 迁出〕实现归独立组件 moecat-auth，本节任务作废）

> **迁出注记（I-4.2，2026-11-06 用户纠偏）**：本需求的实现已改由独立组件 `specs/specs/moecat-auth/` 承接（用户裁定「app 只定义、不实现」——登录状态存放位置、取 token 入口、每个 request 带 token 的协议由本聚合根只定义，见 `specify/` 第 13 轮协议补充 API-13 与 `data-model.md` §9.5；登录、注册、服务端鉴权的实现归 moecat-auth）。**moecat-auth 已交付**（其阶段 B 第 1/2 批 + 阶段 C 归档，报告第 6/7 轮；移动端实现落 `src/moecat/auth/` 与 `comm/authToken.ts`，登录链路集成测试为 `MoeCatAuthLoginIT`/`MoeCatAuthSessionIT`/`MoeCatAuthTokenIT`）。本节以下任务（T22~T27）按旧口径（本地模拟、零真实后端）起草，**全部作废**——实际实现与验收以 moecat-auth 组件 `specify/` 冻结契约与其 AC-1~AC-11 为准；本聚合根 `specify/` 的 IP-10/IT-10（`MoeCatAuthIT`）名义由 moecat-auth 三 IT 取代。本节保留作任务史留痕，交付清理由 converge 按 moecat-auth 台账裁定。

本需求目标（原口径，已作废）：登录界面（手机号+验证码+协议勾选+第三方占位）+ 本地登录会话（session 分区唯一真源）+ 登录守卫（order:20，隐私同意 order:10 在前），零真实后端。
本需求独立验证：`npm test`（auth 单测全绿）+ `npx jest --testPathPattern='__tests__/it/' --runInBand`（IT-10 全绿）+ quickstart §4 P-9 手验 10 项 + S-9 三条命中口径。

- [ ] T23 [P] 单元测试：auth 会话模块（先写、跑失败）
  - 输入: api.md API-12、data-model.md §9.1/§9.2（session 形状、AuthResult 四类固定顺序）；输出: `__tests__/moecat/auth.test.ts`；验收点: ↔ AC-43（四类失败一一对应/含分隔符号码通过）、AC-44（倒计时口径）、AC-45（登录写会话/重复登录不重复注册）、AC-46（唯一写入口）；文件范围: 允许 `__tests__/moecat/auth.test.ts`；验证命令: `npx jest __tests__/moecat/auth.test.ts`（先 FAIL）
  - 依赖: T5
- [ ] T24 auth 会话模块实现
  - 输入: api.md API-12、data-model.md §9.1~§9.2、DEC-13/14/16/18（auth 域目录、内存态 persist:'none'、守卫 order:20）；输出: `src/moecat/auth/{types,index}.ts`（registerAuth/sendCode/signIn/signOut/useAuth）；不变量: 会话写入唯一入口（页面/守卫只读）、零上行请求/零 AsyncStorage/零旧持久化键（AC-49）、任意 6 位数字为有效码、倒计时 60s 可测（纯函数时钟注入）；验收点: ↔ AC-43, AC-44, AC-45, AC-46, AC-49；文件范围: 允许 `src/moecat/auth/`（types/index）；验证命令: `npx jest __tests__/moecat/auth.test.ts`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T5, T7, T23
- [ ] T25 [P] 单元测试：LoginScreen（先写、跑失败）
  - 输入: spec.md F-9 界面元素表、ui.md §4.1 视觉规格、AC-42/AC-48；输出: `__tests__/moecat/LoginScreen.test.tsx`（平台取值注入断言 Apple 仅 iOS 可见）；验收点: ↔ AC-42（元素齐备/无注册控件）、AC-44（按钮禁用态）、AC-48（三入口占位提示/会话不变/零网络）；文件范围: 允许 `__tests__/moecat/LoginScreen.test.tsx`；验证命令: `npx jest __tests__/moecat/LoginScreen.test.tsx`（先 FAIL）
  - 依赖: T24
- [ ] T26 LoginScreen 实现
  - 输入: ui.md §4.1（装配于 LaunchGate 容器外、视觉规格表、控件→文案键→AC 追溯表）、spec.md F-9、DEC-17（3 图标经资源注册表登记，缺项灰块占位）、CHK-23（文案键与译文由本条登记处登记）；输出: `src/moecat/auth/LoginScreen.tsx` + `src/moecat/auth/i18n-entries.ts`（登录屏文案键登记）+ `src/moecat/assets/registry.entries.ts` 登记 3 图标（占位资源）+ `src/moecat/i18n/schema.ts` 增补 `auth.*` 键 + `src/moecat/i18n/locales/zh.ts`（默认语种文件，本条登记处产出——auth 屏所需键的 zh 译文）；不变量: 界面零文案字面量（经 t()）、零色值字面量（经 tokens）、不置灰主按钮、失败就地提示不弹窗、Apple 仅 iOS 条件渲染（显式平台取值注入）；验收点: ↔ AC-42, AC-43, AC-44, AC-48, AC-49；文件范围: 允许 `src/moecat/auth/LoginScreen.tsx`、`src/moecat/auth/i18n-entries.ts`、`src/moecat/assets/registry.entries.ts`、`src/moecat/i18n/{schema.ts,locales/zh.ts}`（仅追加登录屏条目）；验证命令: `npx jest __tests__/moecat/LoginScreen.test.tsx`（转 PASS）+ `npx tsc --noEmit`
  - 依赖: T13, T24, T25
- [ ] T27 集成测试 IT-10 MoeCatAuthIT 落地
  - 输入: integration-test.md IP-10（8 组断言 + 装配同构声明）；输出: `__tests__/it/MoeCatAuthIT.test.tsx`；不变量: 真渲染 App→Store→LaunchGate→LoginScreen 两段装配、不得由测试直接 store.write('session') 喂登录成功、会话写入必须由页面真实 onPress 触发；验收点: ↔ IP-10 / IT-10（AC-42~AC-49）；文件范围: 允许 `__tests__/it/MoeCatAuthIT.test.tsx`；验证命令: `npx jest __tests__/it/MoeCatAuthIT.test.tsx`（全绿）
  - 依赖: T26, T19
- [ ] T28 手验 quickstart §4 P-9（人工）
  - 输入: quickstart.md §4 第 10 步 10 项；输出: 手验记录 + S-9 三条命令结果；验收点: ↔ AC-42~AC-49 目视面 + AC-49 静态面；文件范围: 无；验证命令: `npm run web` + quickstart §3 S-9
  - 依赖: T27, T20

## 20261104_moecat-i18n 多语言机制

本需求目标：多语言机制（键集与取值表分离 + 统一取用入口 + 运行时切换 + 三级回落 + 语言状态单一真源），零预置语种与译文（机制部分已并入 shell 批次 T12/T13，本节交付集成测试与手验收口）。
本需求独立验证：`npx jest --testPathPattern='__tests__/it/' --runInBand`（IT-9 全绿）+ quickstart §4 P-7 手验 + S-8 三条命中口径。

- [x] T29 集成测试 IT-9 MoeCatI18nIT 落地（含测试语种装配）——7 组断言全绿（2026-11-06）；实现期修复：i18next lowerCaseLng（BCP-47 规范化致 bundle miss）+ registerLanguageSlice 桥接幂等（reset 后恢复）；证据 __tests__/it/MoeCatI18nIT.test.tsx
  - 输入: integration-test.md IP-9（7 组断言 + 装配同构声明）、quickstart §4 P-7（测试语种文件验完撤除）；输出: `__tests__/it/MoeCatI18nIT.test.tsx` + 测试用语种文件（测试内登记处注册、不留在交付代码）；不变量: 语言分区经公开 registerSlice 注册、取值表经 locales/ 目录真实文件导入、切换经公开 setLanguage()、不得测试直写语言分区或以 props 喂文案；验收点: ↔ IP-9 / IT-9（AC-37~AC-40）；文件范围: 允许 `__tests__/it/MoeCatI18nIT.test.tsx`（测试语种文件仅存于测试夹具路径）；验证命令: `npx jest __tests__/it/MoeCatI18nIT.test.tsx`（全绿）
  - 依赖: T13, T19
- [ ] T30 手验 quickstart §4 P-7（人工）——已具备执行条件（IT-9 全绿后手验出口）
  - 输入: quickstart.md §4 第 9 步；输出: 手验记录 + S-8 三条命令结果；验收点: ↔ AC-37~AC-40 目视面；文件范围: 无（测试语种文件验完撤除）；验证命令: `npm run web` + quickstart §3 S-8
  - 依赖: T29, T20

## 2026-11-06 第 14 轮用户纠偏（冻结后增量，待复评）

用户裁定「『真实服务端通道联调（上行真实端点 + 下行真实 WS 推送）』要求做」「要求做，至少支持英文、中文两种」。本轮不改变 F-1~F-9 判据与冻结技术契约，只解除状态并落地实现。

- [x] T31 真实服务端通道联调落地与实跑（IP-11 / IT-11）——2026-11-06 完成
  - 输入: `xiaozhi-esp32-server-api.md` §3.1/§3.4 已冻结契约、`integration-test.md` IP-11 六组断言；输出: 服务端 `core/api/app_ws_handler.py`（首帧认证 / 认证超时 5s / 活性 60s / 心跳不回显 / 重连快照）+ `core/http_server.py` 注册 `GET /xiaozhi/app/ws`；dev 启动脚本 `scripts/dev_app_server.py`（复用真实 `UserHandler` + app 处理器、内存配置、**仓外独立库** `/tmp/moecat_dev.db` 种子专用账号 `13800000000` 与绑定设备 `dev-moecat-it`、端口 8013 避开既有 8003 上游服务）；`scripts/verify_app_ws.py` Python 端到端校验；移动端 `__tests__/it/MoeCatRealServerIT.test.tsx` + `jest.it.config.cjs`（`@jest-environment node` 提供真实 `fetch`/`WebSocket`）；`core/user/register.py` 返回结构化 `code`（`CONFLICT`/`INVALID_PARAM`）+ `user_handler.handle_register` 映射
  - 不变量: 不改动设备端 `/xiaozhi/v1/` WS 任何逻辑；不绑死端点与凭据（`MOECAT_REAL_SERVER_BASE_URL` 环境变量注入，未设则 `it.skip` 登记 SKIPPED(env)）；不污染被 git 跟踪的 `data/xiaozhi.db`（已核实并还原）；JWT 校验复用 `auth.jwt_secret` 单点
  - 验收点: ↔ IP-11 断言 ①~⑥ + 全链路（AC-41、AC-32；server 份 §2/§3/§4）
  - 文件范围: 允许 `xiaozhi-esp32-server/core/api/app_ws_handler.py`、`core/http_server.py`、`core/user/register.py`、`core/user/user_handler.py`、`scripts/dev_app_server.py`、`scripts/verify_app_ws.py`、`.gitignore`（忽略 `.venv/`）；允许 `xiaozhi-esp32-mobile/__tests__/it/MoeCatRealServerIT.test.tsx`、`jest.it.config.cjs`；禁止设备端通道、禁止改动冻结契约文件
  - 验证命令: `python scripts/verify_app_ws.py`（三段全绿）；`MOECAT_REAL_SERVER_BASE_URL=http://127.0.0.1:8013 MOECAT_REAL_SERVER_AUTH_TIMEOUT_MS=2500 npx jest --config jest.it.config.cjs --runInBand --forceExit`（7/7 全绿）；服务端 `pytest tests/test_user_login_contract.py tests/test_auth_middleware_it.py -q`（21 passed）
  - 依赖: 无（IP-11 已登记）
- [x] T32 多语言至少中英双语 + 语言切换入口（Q2）——2026-11-06 完成
  - 输入: `20261102_moecat-me` 的 `Lang` 屏占位、`specify/` F-8 机制（键集/取值表/唯一取用入口/语言分区单一真源）；输出: `me/i18n-entries.ts`（`lang.*` 键）、`i18n/schema.ts` 并入键集、`locales/zh.ts` 与 `en.ts` 补中英译文、`locales/register.ts` 新增 `listLocales()`、`me/LangScreen.tsx`（动态枚举语种 + `setLanguage()` 切换）、`nav/registry.ts` 把 `Lang` 屏 `component: null` 接线为 `LangScreen`、`__tests__/it/MoeCatLangIT.test.tsx`（3 组断言）
  - 不变量: 零文案字面量（全部 `t(key)`）、零色值字面量（全部 `tokens.*`）、零网络请求/帧（语言支线与通信支线解耦 INV-2/INV-10）；默认语种 `zh` 装配不变（DEC-11）；新增语种只需登记取值表、不改机制代码
  - 验收点: ↔ AC-37~AC-40（IT-9 既有 7 组）+ 默认中文装配 + 运行时切换（IT-9③/④ 既有 + MoeCatLangIT）
  - 文件范围: 允许 `xiaozhi-esp32-mobile/src/moecat/me/`、`i18n/schema.ts`、`i18n/locales/{zh,en,register}.ts`、`nav/registry.ts`、`__tests__/it/MoeCatLangIT.test.tsx`；禁止改动业务屏既有译文键与机制层其它文件
  - 验证命令: `npx jest __tests__/it/MoeCatLangIT.test.tsx __tests__/it/MoeCatI18nIT.test.tsx --runInBand`（3 + 7 全绿）+ `npx tsc --noEmit`（0 错误）+ `npx jest --runInBand --forceExit`（41 套件 / 242 用例不降）
  - 依赖: T13（i18n 机制）、T29（IT-9）

## 2026-11-07 第 15 轮用户纠偏（底部导航不要背景透明，`20261106-spec-01`）

用户拍板方案 A：新增导航专用实色令牌，不改共享 `panel` 键、不连及其它 10+ 处消费方；变更记录 `F-CHA-03` / `D-CHA-02` / `UI-CHA-02` / `DM-CHA-02`。

- [x] T33 导航专用不透明底色落地（F-1 / AC-5 / IP-4）
  - 输入: spec.md F-1 界面元素表与 AC-5（底色为不透明实色）、ui.md §1.2 / §2（`nav.bg`）、data-model.md §5.1 域组登记、design.md 增量日志 `D-CHA-02`；输出: `src/moecat/theme/schema.ts` 增 `nav` 域组声明、`src/moecat/theme/values.ts` 增 `nav.bg` 实色取值、`src/moecat/nav/MoeCatTabBar.tsx` 底色改取 `tokens.nav.bg`、`__tests__/it/MoeCatThemeIT.test.tsx` IP-4③/④ 断言回改并新增 AC-5 不透明断言、`__tests__/moecat/theme.test.ts` 新增 AC-5 机制级断言
  - 不变量: `schema.ts` / `tokens.ts` 零色值字面量（AC-12，S-1 扫描命中 0）、`values.ts` 是唯一取值表、语义色 10 键键集与 AC-10 计数不变、共享 `panel` 取值与其它 10+ 处消费方零改动、AC-11「改取值即整屏变」仍成立
  - 验收点: ↔ AC-5（渲染树底色不含 alpha 通道 + 取自令牌）、AC-10 / AC-11 / AC-12 回归、IP-4 / IT-4 六组断言全绿
  - 文件范围: 允许 `src/moecat/theme/{schema,values}.ts`、`src/moecat/nav/MoeCatTabBar.tsx`、`__tests__/it/MoeCatThemeIT.test.tsx`、`__tests__/moecat/theme.test.ts`；禁止改动其它 `tokens.panel` 消费方、禁止新增色值字面量到机制文件
  - 验证命令: `npx tsc --noEmit` + `npx jest __tests__/it/MoeCatThemeIT.test.tsx __tests__/moecat/theme.test.ts --runInBand` + quickstart S-1
  - 依赖: T3（主题令牌机制）、T15（IP-4 / IT-4）
  - 证据（2026-11-07）：TDD 先红 3 例 → 定向 14/14 绿；全量 58 套件 / 358 用例 0 failed（7 skipped）；`npx tsc --noEmit` 0 错、定向 eslint 0 错、`npm run web:build` PASS；S-1 本轮改动文件命中 0。全局 S-1 的 1 处命中为 `src/moecat/ai/controls/SettingSlider.tsx:184` 注释内原型色值，属 moecat-ai 既存、与本轮无关，未改。

---

- 任务计数：**33**（shell 22 / auth 6 / i18n 2 / 第 14 轮 2 / 第 15 轮 1；另 `20261111_device-switch-online` 4 项〔T34~T37〕、`20261112_cross-tab-back` 3 项〔T38~T40〕、`20261112_device-switch-reset` 3 项〔T41~T43〕均已随交付清除，任务号为其历史占用——证据快照见 `review/review.md`）；测试任务均先于对应实现任务。
- 可并行组：批次 1 内 `{T2,T4,T6,T8,T10,T12}`（测试先写，互不重叠）→ `{T3,T5,T7,T9,T11,T13}`（实现，store 先行、comm/i18n/launch 依赖 store）；批次 2 内 `{T16,T18}` 可与 T15 并行；auth 簇 `{T23,T25}` 串行于 T24；cross-tab-back：`{T38,T39}` → T40；device-switch-reset：`{T41,T42}` → T43。
- 依赖顺序：T1 → {T2→T3, T4→T5, T6→T7, T8→T9, T10→T11, T12→T13} → T14→T15 → T16→T17 → T18 → T19 → T20 → T21/T22；auth：T23→T24→T25→T26→T27→T28；i18n：T29→T30；第 14 轮：T31 ∥ T32（互不重叠，可并行）；第 16 轮：{T38,T39}→T40、{T41,T42}→T43（两需求文件范围不重叠，可交错推进）。
- 平台配置落库任务：无（design.md §1.6 / data-model.md §11 均 N/A，本组件无实体/视图/字典/菜单，不涉及 vp-config）。

## 20261115_ai-switch-recover 机制层回放帧对帧监听器可见

本需求目标：comm 竞态回放合入暂存帧后补派发帧监听器恰 1 次（帧内容与暂存帧一致），使回放帧与正常到达路径对全部帧消费方同构；消费方零改动。
本需求独立验证：`npx jest __tests__/moecat/comm-replay-dispatch.test.ts __tests__/it/MoeCatReplayDispatchIT.test.tsx` 全绿 + 既有 `__tests__/moecat/comm-switch-reset.test.ts` 无回归即视为本需求完成。

- [x] T44 [P] 单元测试先行：comm 回放派发（先写、跑失败、先红复现）
  - 输入: spec.md F-10 行为联动 / AC-107、design.md 20261115 增量节；输出: `__tests__/moecat/comm-replay-dispatch.test.ts`（沿 comm-switch-reset.test.ts 先例）——① 竞态编排（B 快照帧先到被暂存 → applyServerList 切 B）→ 回放合入后订阅回调恰派发 1 次、帧 n='state' 且 d 与暂存帧一致（含 deviceId）；② 镜像切无关设备 C → 派发数 0；③ 正常到达帧派发恰 1 次（不回归）；④ 复位写入（currentId 变化、无暂存匹配）不派发；不变量: 帧形状与 decodeFrame 产物同构、复位写入仍不派发（AC-104 口径）、忽略计数不补偿；验收点: ↔ AC-107；文件范围: 允许 `__tests__/moecat/comm-replay-dispatch.test.ts`（新增）；验证命令: `npx jest __tests__/moecat/comm-replay-dispatch.test.ts`（实现前须红——先红复现失败点落在「回放后无派发」）；依赖: 无
- [x] T45 comm.ts 实现：回放合入后补派发帧监听器恰 1 次
  - 输入: T44 用例；输出: `src/moecat/comm/comm.ts` `onDevicesMirrorChanged`——暂存回放分支在 `store.write` 之后同步按 handleFrameText 正常路径同序派发（构造与正常帧同构的 PushFrame：n='state'、t='evt'、d=暂存载荷；写分区 → lastOwnedDeviceId 对齐 → 逐 listener 派发恰 1 次）；无关设备不派发；复位写（无暂存）不派发；不变量: 帧形状单点（不另立第二套构造）、派发顺序与正常帧到达路径一致（写分区后派发）、AC-104/AC-105 既有口径零回归；验收点: ↔ AC-107、T44 全绿、`__tests__/moecat/comm-switch-reset.test.ts` 无回归；文件范围: 允许 `src/moecat/comm/comm.ts`；禁止改 `src/moecat/ai/`（归 moecat-ai/T18）、frame.ts / registry.ts；验证命令: `npx jest __tests__/moecat/comm-replay-dispatch.test.ts __tests__/moecat/comm-switch-reset.test.ts __tests__/moecat/comm.test.ts` + `npx tsc --noEmit`；依赖: T44
- [x] T46 集成测试 IT-18：MoeCatReplayDispatchIT 落地 + 回填
  - 输入: integration-test.md IP-18 四组断言（回放派发恰 1 次 / 无关不派发 / 正常帧不回归 / 复位不派发）；输出: `__tests__/it/MoeCatReplayDispatchIT.test.tsx`——真装配 + 真实推送通道注入 + applyServerList 真实写入口、订阅计数桩（comm.subscribe 真实登记、消费方只计数不写分区）；断言 4 组逐条兑现；测试类名回填 integration-test.md IP-18 小节；不变量: 装配同构（不桩 Store/Comm/Navigator）；验收点: ↔ IP-18 / IT-18（AC-107）；文件范围: 允许 `__tests__/it/MoeCatReplayDispatchIT.test.tsx`（新增）、`specs/specs/moecat-app/specify/integration-test.md`（仅回填行）；验证命令: `npx jest __tests__/it/MoeCatReplayDispatchIT.test.tsx`；依赖: T45
  - 可并行组: {T17, T44}；依赖顺序: T44 → T45 → T46（与 moecat-ai T17→T18 并行推进，文件范围不重叠）

## 20261202_device-info-align 第二轮（ota 推送帧旁路登记，batchId -03）
本需求目标：机制层新增 `ota` 推送事件并写入 `device` 分区 `upgrade` 字段组。
本需求独立验证：jest 帧→分区断言 + IT-20 全绿。
- [x] T47 单测先红：`__tests__/moecat/comm/push_ota.test.ts`（登记校验/device_id 归属过滤/未登记丢弃/缺字段不出帧），先跑失败；验收点↔CHK-1/DEC-1；文件范围 `src/moecat/comm/`+该测试；验证命令 jest 定向。
- [x] T48 实现+回填：推送登记表增 `ota` 行、`device` 分区增 `upgrade` 字段组（kind/status/stage/progress/reason/ts），校验后合并写入、device_id 不匹配整帧丢弃；回填 IT 增量测试类；依赖 T47；验证命令 jest+tsc。
