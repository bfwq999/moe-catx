# 任务清单：sleep（在途）

## 20261108_sleep-offline-hint

本需求目标：设备明确离线（`device` 分区 `online === false`）时，移动端睡眠页在当前播放条下方常驻一行离线提示（文案键 `sleep.now.offlineHint`），未知态不显示；不禁用按钮、不拦截请求；server / embedded2 零改动。设计真源 `../specify/xiaozhi-esp32-mobile-ui.md` §6.2、`../specify/spec.md` F-8 能力⑦ / AC-22。

本需求独立验证：`npx jest __tests__/sleep` 全绿（含新增 AC-22 用例与 IT-11 断言）+ `npx tsc --noEmit` 零新增错误 + 定向 eslint 0。

- [x] T1 [P] 提示文案键登记
  - 输入: `../specify/xiaozhi-esp32-mobile-ui.md` §6.2 文案口径；输出: `src/moecat/sleep/i18n-entries.ts` 追加 `sleep.now.offlineHint`（「当前播放条」组）+ `src/moecat/i18n/locales/zh.ts`（「设备不在线，无法播放，请检查设备是否联网」）+ `src/moecat/i18n/locales/en.ts`（对应英文）；不变量: 键集与译文一一对应、en 无中文、页面零文案字面量；验收点: ↔ F-8/AC-22（文案侧）；文件范围: 允许上述三文件；验证命令: `npx tsc --noEmit`
  - 依赖: 无
  - 证据（2026-11-08）: 三文件落位；`npx tsc --noEmit` 本需求文件零类型错误（既有基线错误为 device status / nav popToTop，与本轮无关）
- [x] T2 AC-22 派生单测先行（先红）
  - 输入: `../specify/spec.md` AC-22 判定句；输出: `__tests__/sleep/it/MoeCatSleepOfflineHintIT.test.tsx` 三例——①离线态渲染提示且文案 = zh 值（注入前未知态不渲染）②未知态（未上报 online）/ 明确在线态不渲染、离线态渲染（对照）③离线态下播放按钮仍翻转并照常发出 `POST /xiaozhi/app/sleep/play`（不禁用、不拦截，按增量计数断言）；不变量: 测试名带 AC-22、断言渲染树、不桩被测模块本体；验收点: ↔ F-8/AC-22；文件范围: 允许 `__tests__/sleep/`；验证命令: `npx jest __tests__/sleep`
  - 依赖: T1
  - 证据（2026-11-08）: 先红确认（离线渲染断言红、未知态断言绿，红因 = 实现缺失）；装配补 `assembleHome()` 重注册 state 事件（reset 后 comm/registry.ts 顶层行不重跑，否则 state 帧被整帧丢弃）
- [x] T3 睡眠屏装配离线提示渲染
  - 输入: `../specify/xiaozhi-esp32-mobile-ui.md` §6.2、home / me 屏容忍分区读先例；输出: `src/moecat/sleep/SleepScreen.tsx` 容忍分区读抽通用 `useTolerantSlice(sliceId, fallback)`（sleep 与 device 两用，同构先例）、`deviceRaw.online === false` 判定、`<SleepNowPlayingBar/>` 与 `<SleepTimerCard/>` 之间条件渲染 `<Text testID="sleep-offline-hint">`（`tokens.warn` + `tokens.fontSize.caption`）；不变量: 页面零写入零帧感知、零定时器、零色值 / 文案字面量、`state.ts` 与 `SleepNowPlayingBar.tsx` 零改动；验收点: ↔ F-8/AC-22；文件范围: 允许 `src/moecat/sleep/SleepScreen.tsx`；验证命令: `npx jest __tests__/sleep`（T2 红转绿）+ `npx tsc --noEmit`
  - 依赖: T1, T2
  - 证据（2026-11-08）: 红转绿；`state.ts` / `SleepNowPlayingBar.tsx` / 机制层 / server / embedded2 零改动（git diff 核对）
- [x] T4 IT-11 断言 + 验证总闸
  - 输入: `../specify/integration-test.md` 变更记录（IT-11 增离线提示断言）；输出: `__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 断言①增未知态无离线提示回归锚点；验证总闸回填证据、勾选任务、刷新 `loop-state.json`；不变量: 不删题不降断言；验收点: ↔ F-8/AC-22 + IP-11；文件范围: 允许 `__tests__/sleep/**`、`specs/specs/sleep/loop-state.json`；验证命令: `npx jest __tests__/sleep && npx tsc --noEmit`
  - 依赖: T3
  - 证据（2026-11-08）: sleep 定向 9 套件 / 48 用例全绿（基线 45 + 新增 3）；全量对账 worktree 5 failed / 444 passed / 460 total vs master 基线 5 failed / 441 passed / 457 total——失败套件与用例名完全一致（device status / nav popToTop 既有缺陷）、零新增失败；`npx tsc --noEmit` 本轮文件零类型错误；定向 `npx eslint src/moecat/sleep __tests__/sleep` 0

依赖顺序：T1 → T2 → T3 → T4。

**完工证据（20261108_sleep-offline-hint · 2026-11-08 实现会话回填）**

- AC 覆盖：AC-22 由带 AC 号的测试方法守护（`MoeCatSleepOfflineHintIT.test.tsx` 三例 + IT-11① 回归锚点，`grep AC-22` 可定位）；AC-1~AC-21 既有测试零改动零回归。
- 集成点：矩阵缺口仍 0（无新增跨单元集成点）；IT-11 未弱化。
- 改动面：`src/moecat/sleep/SleepScreen.tsx`、`src/moecat/sleep/i18n-entries.ts`、`src/moecat/i18n/locales/{zh,en}.ts`、`__tests__/sleep/it/MoeCatSleepOfflineHintIT.test.tsx`（新增）、`__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx`（+2 行锚点）；机制层 / server / embedded2 / DDL 零改动。
- 手验项：Web / 真机目视离线提示（随真实设备离线）归 ⑤ UAT。

## 20261109_sleep-offline-play-guard

本需求目标：设备明确离线（`device` 分区 `online === false`）时，移动端睡眠页起播入口封锁——播放/暂停钮与停止钮禁用不可点（请求不发出）、播放态自动转停止（登记模块既有 `stopSleep()` 口径）、白噪音六项可点但不触发播放（仅切选中噪音、不置播放态不发请求）；离线提示常驻保留、未知态交互照旧；server / embedded2 / 机制层零改动。设计真源 `../specify/design.md` 20261109 回流节、`../specify/xiaozhi-esp32-mobile-ui.md` §6.2、`../specify/spec.md` F-8 能力⑦ / AC-22。

本需求独立验证：`npx jest __tests__/sleep` 全绿（含改写后 AC-22 用例与 IT-11 断言）+ `npx tsc --noEmit` 零新增错误 + 定向 eslint 0。

- [x] T1 [P] 登记模块离线降级写入口
  - 输入: `../specify/design.md` 20261109 回流节（INV-2/INV-3 写入入口唯一）；输出: `state.ts` 新增 `selectSleepNoise(noise)`（仅写 `{ noise }`、不置播放态）；不变量: 分区写入只经登记模块、机制层冻结契约零修改；回链验收点: ↔ F-8/AC-22④；文件范围: `src/moecat/sleep/state.ts`；验证命令: `npx tsc --noEmit`
  - 依赖: 无
  - 证据（2026-11-09）: `selectSleepNoise` 已落地（`state.ts`，注释带 AC-22 与需求 ID）；`npx tsc --noEmit` 本轮文件零错误
- [x] T2 [P] 播放条控件禁用
  - 输入: `../specify/xiaozhi-esp32-mobile-ui.md` §6.2（禁用灰化、零色值字面量）；输出: `SleepNowPlayingBar.tsx` 新增 `controlsDisabled` prop，播放/暂停与停止钮 `Pressable disabled` + `opacity` 灰化去外发光；不变量: tokens 唯一取值表不新增键、零新增文案键；回链验收点: ↔ F-8/AC-22②；文件范围: `src/moecat/sleep/SleepNowPlayingBar.tsx`；验证命令: `npx tsc --noEmit`
  - 依赖: 无
  - 证据（2026-11-09）: `controlsDisabled` 已落地（默认 false 兼容既有调用）；灰化样式 `opacity 0.4 + shadowOpacity 0`，零色值字面量、零 token 新键；`npx tsc --noEmit` 零错误
- [x] T3 屏装配层封锁与自动停止
  - 输入: `../specify/design.md` 20261109 回流节；输出: `SleepScreen.tsx`——`controlsDisabled={deviceOffline}` 下传；`onTogglePlay` / `onStop` 离线 no-op（双保险）；`onPickNoise` 离线走 `selectSleepNoise`（不发请求）；自动停止 effect（`deviceOffline` 变化经既有 `stopSleep()` 写入口）；不变量: 页面零分区直写、零定时器新增（AC-19）、状态响应 effect 非定时器；回链验收点: ↔ F-8/AC-22②③④；文件范围: `src/moecat/sleep/SleepScreen.tsx`；验证命令: `npx tsc --noEmit`
  - 依赖: T1、T2
  - 证据（2026-11-09）: 四处封锁逻辑已落地（判定同源 `deviceOffline = deviceRaw.online === false`）；自动停止为状态响应 effect、无定时器新增；`npx tsc --noEmit` 零错误
- [x] T4 AC-22 派生用例改写 + IT-11 断言扩展 + 回归
  - 输入: `../specify/integration-test.md` 20261109 增量日志（IT-11 断言①~④）；输出: `MoeCatSleepOfflineHintIT.test.tsx` 改写（离线禁用零请求 / 自动停止 / 白噪音降级 / 未知态照旧回归锚点）；验证总闸回填证据、勾选任务、刷新 `loop-state.json`；不变量: 不删题不降断言；回链验收点: ↔ F-8/AC-22 + IP-11；文件范围: `__tests__/sleep/**`、`specs/specs/sleep/loop-state.json`、`specs/specs/sleep/tasks/tasks.md`；验证命令: `npx jest __tests__/sleep && npx tsc --noEmit && npx eslint src/moecat/sleep __tests__/sleep`
  - 依赖: T3
  - 证据（2026-11-09）: sleep 定向 9 套件 / 48 用例全绿（AC-22 三例按新口径改写）；全量对账 worktree 3 failed 套件 / 5 failed / 455 passed / 471 total 与 master 主工作区完全一致（nav / device status 既有缺陷）、零新增失败；`npx tsc --noEmit` 本轮文件零错误；定向 `npx eslint src/moecat/sleep __tests__/sleep` 0

依赖顺序：T1 / T2 并行 → T3 → T4。

**完工证据（20261109_sleep-offline-play-guard · 2026-11-09 实现会话回填）**

- AC 覆盖：AC-22 由带 AC 号的测试方法守护（`MoeCatSleepOfflineHintIT.test.tsx` 三例按新口径改写——禁用零请求 / 未知态与在线态照旧 / 自动停止 + 白噪音降级，`grep AC-22` 可定位）；AC-1~AC-21 既有测试零改动零回归。
- 集成点：矩阵缺口仍 0（无新增跨单元集成点）；IT-11 断言按 20261109 增量日志扩展、未弱化（IT-11① 未知态回归锚点保留于 `MoeCatSleepScreenIT.test.tsx`）。
- 改动面：`src/moecat/sleep/state.ts`（+`selectSleepNoise`）、`src/moecat/sleep/SleepNowPlayingBar.tsx`（+`controlsDisabled`）、`src/moecat/sleep/SleepScreen.tsx`（封锁 + 自动停止）、`__tests__/sleep/it/MoeCatSleepOfflineHintIT.test.tsx`（改写）；机制层 / server / embedded2 / DDL / 文案键 / token 键零改动。
- 手验项：Web / 真机目视禁用灰化与自动停止（随真实设备离线）归 ⑤ UAT。

## 20261101_task-launcher
本需求目标：把本组件既有 3 个任务创建点经 framework 统一任务门面（TaskLauncher::Launch）创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更（机制本体见 framework/specify/spec.md F-9，迁移基线见 framework/specify/design.md §5.2）。本组件 F/AC 正文不改动。

本需求独立验证：构建通过且 `test/boot/check_task_caps.sh` 收口扫描零命中（本组件创建点已非白名单外直接调用）。

- [x] T1 功能：迁移本组件 3 个任务创建点经 TaskLauncher::Launch（原值平移：sleep_fx（8192B/优先级2/绑核0/内部，sleep_dial.cc:75）、sleep_theme_dl（20480B/优先级5/不绑核/内部，sleep_theme_download.cc:97）、睡眠解码/播放任务（65536B/优先级4/绑核0/PSRAM，sleep_audio.cc:55-56））
  - 输入: framework `task/include/task_launcher.h` Launch 签名 + design §5.2 基线表对应行；输出: 3 处改走 Launch、参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变（含 ota 静态栈特例保留原创建形态、仅经门面登记）；验收点: ↔ framework AC-74, AC-79；文件范围: 允许 main/sleep/sleep_dial.cc、main/sleep/sleep_theme_download.cc、main/sleep/sleep_audio.cc（路径以实际仓库为准，实现前核对）；验证命令: `idf.py build` + `bash test/boot/check_task_caps.sh`
  - 依赖: framework/T3

依赖顺序：framework/T3 → T1

## 20261103_sleep-theme-package

本需求目标：①睡眠主题资源**只存服务端**（设备端 `main/assets/sleep/{0,1}` 烤入的六套主题回退为仅 `KEEP.md` 占位）；②主题投放单元**重新设计**为单主题单文件容器 `SLTP` v1（`sleep_<id>.sltp`），一次下载 → 整包校验 → 解包到备用槽 → 翻槽原子生效；③场景定义随包下发（服务端新增主题不改设备代码、不重新烧录）。设计真源见 `../specify/data-model.md` §5/§6，契约见 `../specify/xiaozhi-esp32-server-api.md` §1.1/§1.4/§5 与 `../specify/xiaozhi-esp32-embedded2-api.md` §1.14/§1.17。

本需求独立验证：`pytest tests/test_sleep_theme_pack.py tests/test_sleep_theme_push.py` 绿；host 单测（睡眠容器解析）全绿；`idf.py build`（MOE-CAT XD 板）退出码 0。

- [x] T1 功能：服务端主题包打包工具 `pack_sleep_theme.py`（散件 → `sleep_<id>.sltp`，产出前自校验 §5.1 判据；必需条目缺失/底图非 360×360·4:4:4/超 1 MB 显式报错）
  - 输入: `xiaozhi-esp32-server/data/sleep/<id>/` 下 `sleep_<id>.jpg`（必需）/`sleep_<id>.fxz`/`scene.json`/`meta.json`（可选）；输出: 同目录 `sleep_<id>.sltp`（`SLTP` v1 字节布局）+ 控制台自校验结论；不变量: 同一散件 → 同一容器字节；整包 CRC32 与条目 CRC32 自洽；容器可被设备端同一判据接受；验收点: ↔ F-1 AC-12；文件范围: 允许 `xiaozhi-esp32-server/data/sleep/tools/pack_sleep_theme.py`（新增）、`xiaozhi-esp32-server/data/sleep/<id>/sleep_<id>.sltp`（产物）；验证命令: `python3 data/sleep/tools/pack_sleep_theme.py --all` + `pytest tests/test_sleep_theme_pack.py`
- [x] T2 功能：服务端清单与下发直链（`index.json` 增 `pack` 字段；`handle_list` 的 `theme_pack_url` 改指容器直链 `.sltp`；下载路由按「场景 + 文件名」直出容器字节）
  - 输入: `data/sleep/index.json` + 容器产物；输出: `GET /xiaozhi/sleep/list` 每项含 `pack` 与 `theme_pack_url=<base>/xiaozhi/sleep/download/<id>/sleep_<id>.sltp`；`GET /xiaozhi/sleep/download/<id>/sleep_<id>.sltp` 响应体为容器字节；不变量: 既有 `id/name/path/cover` 字段与 `self.sleep.*` 协议不变；防穿越校验不放松；验收点: ↔ F-1 AC-12、AC-9；文件范围: 允许 `xiaozhi-esp32-server/core/api/sleep_handler.py`、`xiaozhi-esp32-server/data/sleep/index.json`、`xiaozhi-esp32-server/tests/test_sleep_theme_pack.py`、`tests/test_sleep_theme_push.py`；验证命令: `pytest tests/test_sleep_theme_pack.py tests/test_sleep_theme_push.py tests/test_sleep.py`
- [x] T3 功能：设备端容器解析模块（纯逻辑，零板级依赖，host 可单测）——校验 `SLTP` v1 十一条判据 + 条目提取 + 条目内容级校验（底图 360×360/4:4:4、SFXZ 头）
  - 输入: 容器字节缓冲；输出: 校验结论 + 条目列表（名称/kind/偏移/长度/CRC）；不变量: 任一判据不过即整包拒绝（不部分接受）；越界条目拒绝；验收点: ↔ F-1 AC-12；文件范围: 允许 `xiaozhi-esp32-embedded2/main/sleep/include/sleep_theme_pack.h`（新增）、`main/sleep/sleep_theme_pack.cc`（新增）、`test/sleep/` 下对应 host 单测；验证命令: host ctest（睡眠容器解析用例）
- [x] T4 功能：设备端下载器改单文件容器下载（下载 `.sltp` → 容器校验 → 解包写 standby 槽 `.tmp`→`rename` → 条目级校验 → NVS 翻槽 → 回调热替换；失败不翻槽）
  - 输入: 服务端容器直链（origin + 场景 id）；输出: 备用槽内 `sleep_<id>.jpg`/`.fxz`/`.scene.json` 就位 + 活动槽翻至 standby + 回调成功；不变量: 运行期禁 `mkdir`；失败保持旧主题、纯时钟兜底不中断睡眠态；不重启即生效；验收点: ↔ F-1 AC-9/AC-10/AC-11/AC-12；文件范围: 允许 `main/sleep/sleep_theme_download.cc`、`main/sleep/include/sleep_theme_download.h`、`main/sleep/sleep_themes.cc`（URL 构造改容器直链）、`main/sleep/include/sleep_themes.h`；验证命令: host 单测 + `idf.py build`
- [x] T5 功能：场景定义数据驱动（包内 `scene.json` → PSRAM 动态场景；回落链=内置同名场景→静态底图；释放时机随主题卸载）
  - 输入: `scene.json` 文本（§5.3 schema）；输出: 引擎可消费的场景（effects + stars/keys）；不变量: 解析失败/字段缺失不崩溃；缺项按默认值补齐（`p` 补 16 项）；既有六场景内置表行为不变；验收点: ↔ F-1 AC-13；文件范围: 允许 `main/sleep/sleep_scene_def.cc`（新增）、`main/sleep/include/sleep_scene_def.h`（新增）、`main/sleep/sleep_fx.c`（暴露动态场景构造入口）、`main/sleep/sleep_dial.cc`（按包内定义优先渲染）；验证命令: host 单测 + `idf.py build`
- [x] T6 功能：设备端资源清理（删除 `main/assets/sleep/{0,1}` 下 12 个烤入主题文件，恢复仅 `KEEP.md` 占位；同步 `main/assets/README.md` 目录布局表）
  - 输入: 现有 `main/assets/sleep/{0,1}/*`；输出: 两槽各仅含 `KEEP.md`；不变量: 槽目录仍被 assets 镜像预置（防格式化丢弃）；构建不因空目录失败；验收点: ↔ F-1 AC-11（出厂无可用主题→纯时钟兜底）；文件范围: 允许 `xiaozhi-esp32-embedded2/main/assets/sleep/**`、`main/assets/README.md`；验证命令: `idf.py build`（MOE-CAT XD 板）+ 检查 assets 镜像内容
- [x] T7 功能：跨端一致性验证（服务端产出的容器字节与设备端解析器对同一容器给出相同结论；六主题容器逐个过校验）
  - 输入: 服务端 `data/sleep/<id>/sleep_<id>.sltp` 产物；输出: 校验通过记录（逐主题）；不变量: 容器可被设备端判据接受；打包工具自校验与设备端判据同口径；验收点: ↔ F-1 AC-12；文件范围: 允许 `xiaozhi-esp32-server/tests/test_sleep_theme_pack.py`、`xiaozhi-esp32-embedded2/test/sleep/`；验证命令: `pytest tests/test_sleep_theme_pack.py` + host ctest

依赖顺序：T1 → T2（清单直链依赖产物名）；T3 → T4（下载器依赖解析器）；T3 → T5；T6 与 T1~T5 无耦合（可并行）。

- [x] T8 功能（**本轮未实现 · 既有缺口登记**）：服务端主动推送主题包的设备端受理（`action=update_sleep_theme`）
  - 落地事实（本轮已实现，2026-11-03）：设备端 `OnXiaozhiThemeMessage` 新增 `update_sleep_theme` 分支 → `App::UpdateSleepTheme` → `SleepApp::UpdateThemeFromUrl`（受理校验 + 主题 id 推导 + `SleepThemeDownloader::EnsureSceneFromUrl` 按服务端给定完整地址下载 → 校验 → 解包 → 翻槽 → 睡眠态中热替换重绘）；服务端新增 `GET /xiaozhi/sleep/theme/update/{scene_id}`（`handle_theme_update` → `send_xiaozhi(action=update_sleep_theme)`）；移动端睡眠页新增「下发主题」按钮（`updateSleepTheme`）。原缺口事实：`xiaozhi-esp32-server/plugins_func/functions/update_sleep_theme.py` 已能下发 `{"type":"xiaozhi","action":"update_sleep_theme","url":...}`，但设备端 `main/xiaozhi/xiaozhi_app.cc::OnXiaozhiThemeMessage` 无该 action 分支（当前落入「未知 action，忽略」），即 F-5 AC-10 / F-1 AC-10 的**推送入口未落地**（契约见 `../specify/xiaozhi-esp32-embedded2-api.md` §1.16）。
  - 待办：① `SleepThemeDownloader` 增「按给定完整 url 下载容器」入口（当前下载地址由 `origin + 场景 id` 拼接，不接受推送 url）；② `SleepApp` 增主题更新入口（url → 场景 id 推导 → 下载 → 翻槽 → 热替换重绘）；③ `application.h` 增 `UpdateSleepTheme(url)` 转发；④ `xiaozhi_app.cc` 增 `action=update_sleep_theme` 分支。
  - 不变量：与既有数字人 / 时钟推送通道同款（`url` 校验 + 忙拒 + 不重启即生效）；失败保持旧主题、不中断睡眠态。
  - 验收点: ↔ F-1 AC-10、F-5 AC-10/AC-13；文件范围: 允许 `main/sleep/sleep_theme_download.{h,cc}`、`main/sleep/sleep_app.{h,cc}`、`main/include/application.h`、`main/xiaozhi/xiaozhi_app.cc`；验证命令: host 单测 + `idf.py build`
  - 验证：设备端 `idf.py build`（MOE-CAT XD 板 EXIT=0）；服务端 pytest 15/15 绿（新增下发接口 3 例）；移动端 `tsc --noEmit` 无错 + eslint 0 error。

- [x] T9 功能（**本轮未实现 · 缺口登记**）：设备端接服务端睡眠清单（`GET /xiaozhi/sleep/list`）并以清单 `theme_pack_url` 为下载权威地址
  - 落地事实（本轮已实现，2026-11-03）：设备端新增清单缓存单例 `ThemeRegistry()` + 拉清单 `SleepThemeDownloader::FetchThemeList`（GET `<origin>/xiaozhi/sleep/list`，清单接口不要求用户鉴权）+ 地址解析纯函数 `ResolvePackUrl(origin, scene, reg)`（清单 `theme_pack_url` 优先 → OTA 基址拼装回落）；下载前若清单无该场景则先同步拉一次清单（失败静默回落）；纯函数落 `sleep_themes.{h,cc}`（host 可直测）。原缺口事实：`main/sleep/sleep_themes.cc` 的 `SleepThemeRegistry::ParseList`（清单解析）**全工程无人调用**——设备端从未拉取服务端清单；主动拉取路径的下载地址由本地按 OTA 基址拼装（`ThemePackUrl(origin, scene)`）。若服务端对外地址与 OTA 基址不同（host/端口不一致），设备会拉错地址。
  - 待办：① 睡眠态进入/启动时后台 GET `/xiaozhi/sleep/list` 并 `ParseList` 缓存；② 下载地址优先取清单 `theme_pack_url`（服务端权威，含真实 host/端口与容器文件名），缺失时回落 OTA 基址拼装；③ 清单拉取失败静默回落（不阻断睡眠态进入）。
  - 不变量：清单不可达不阻断睡眠态（纯时钟兜底）；下载仍只写备用槽、底图就位才翻槽。
  - 验收点: ↔ F-1 AC-9（动态发现）、AC-12；文件范围: 允许 `main/sleep/sleep_themes.{h,cc}`、`main/sleep/sleep_app.{h,cc}`、`main/sleep/sleep_theme_download.{h,cc}`；验证命令: host 单测 + `idf.py build`
  - 验证：host 单测新增 2 例（清单地址拼装 / 地址权威顺序：清单优先·缺失回落·空清单回落）→ sleep 测试 8/8 绿；`idf.py build`（MOE-CAT XD 板）EXIT=0。

## 20261105 下载基址来源纠正（用户纠偏回流）

本需求目标：主题资源下载基址不再由编译期 `CONFIG_OTA_URL` 推导固定 origin，改为「睡眠下发时由服务端随 `self.sleep.start` 传入的绝对 URL（`theme_pack_url` 容器直链 + 可选 `list_url` 清单地址）作为权威」；设备端移除 `DeriveSleepDownloadOrigin`/`ThemePackUrl`/`ThemeListUrl`/`SetOrigin`/`ResolvePackUrl` 拼装与 OTA 回落，下载一律走 `EnsureSceneFromUrl`（完整直链）。`self.sleep.start` 协议增量（新增可选字段，旧服务端无副作用）。关联三端（embedded2/server/mobile）同归本 spec 管辖；mobile 本轮仅协议同步、无代码改动。

本需求独立验证：host 单测新增「下发直链优先 / 无直链纯时钟兜底零 GET」用例全绿；server pytest 含「`self.sleep.start` 下发 `theme_pack_url`/`list_url`」用例绿；`idf.py build`（MOE-CAT XD 板）EXIT=0。

- [x] T1 功能（embedded2）：移除下载基址编译期来源与拼装——`sleep_app.cc` `Init()` 删除 `DeriveSleepDownloadOrigin(CONFIG_OTA_URL)` 注入；`sleep_theme_download.{h,cc}` 删除 `SetOrigin` / OTA 回落 / `ResolvePackUrl` 拼装分支；`sleep_themes.{h,cc}` 删除 `DeriveSleepDownloadOrigin`/`ThemePackUrl`/`ThemeListUrl`；下载只保留 `EnsureSceneFromUrl`（完整直链）。
  - 输入: 无编译期基址；不变量: 设备零拼装、零 OTA 回落；验收点: ↔ F-1 AC-9/AC-11、F-5 AC-1；文件范围: 允许 `main/sleep/sleep_app.cc`、`main/sleep/sleep_theme_download.{h,cc}`、`main/sleep/sleep_themes.{h,cc}`、`main/include/application.h`（注释同步）；验证命令: host 单测 + `idf.py build`
- [x] T2 功能（embedded2）：`self.sleep.start` 受理改以下发直链为权威——`sleep_app.cc` MCP 处理取可选 `theme_pack_url`（非空且 http(s) 开头则 `EnsureSceneFromUrl(pack_url, scene)`）、可选 `list_url`（非空则 `FetchThemeList(list_url)` 用于枚举）；`url` 仍必填用于场景 id 推导；`theme_pack_url` 缺省/非法不阻断进入（纯时钟兜底）。顺带修 `SceneIdFromManifestUrl` 拒绝分支不可达：空串时 `UpdateThemeFromUrl` 直接拒（不静默回落默认场景）。
  - 输入: MCP `self.sleep.start` 参数（`url` 必填、`theme_pack_url`/`list_url` 可选）；输出: 后台以下发直链下载；不变量: 旧服务端无字段→纯时钟兜底无副作用；验收点: ↔ F-5 AC-1/AC-2；文件范围: 允许 `main/sleep/sleep_app.cc`；验证命令: host 单测
- [x] T3 功能（server）：`sleep_handler.py` `self.sleep.start` 调用（`call_mcp_tool` 入参）随调下发 `theme_pack_url`（`<base>/<scene_id>/sleep_<scene_id>.sltp`）与可选 `list_url`（`<base>/xiaozhi/sleep/list`）；保持 `url`（manifest 地址）与既应答不变。
  - 输入: 现有 `download_url` 推导链；输出: `call_mcp_tool(..., {"url": download_url, "theme_pack_url": pack_url, "list_url": list_url, "duration": duration})`；不变量: 旧设备忽略新增字段无副作用；验收点: ↔ F-5 AC-1；文件范围: 允许 `xiaozhi-esp32-server/core/api/sleep_handler.py`；验证命令: `pytest tests/test_sleep_theme_push.py`
- [x] T4 测试（embedded2）：缺陷驱动补测——新增 host 用例断言「`self.sleep.start` 带 `theme_pack_url` 时 `EnsureSceneFromUrl` 收到该直链、不产生任何 OTA 拼装地址」；「无 `theme_pack_url` 时零 GET、纯时钟兜底」；改既有 `test_ac9_download_origin_from_ota_base` 等断言（移除 OTA 固定基址预期）；保留 `ParseList` 枚举用例。
  - 验收点: ↔ F-5 AC-1、F-1 AC-9/AC-11；文件范围: 允许 `test/sleep/test_sleep_theme_download.cc`、`test/sleep/CMakeLists.txt`；验证命令: `bash test/run_all_host_tests.sh`
- [x] T5 测试（server）：新增单测断言 `self.sleep.start` 下发报文含 `theme_pack_url`/`list_url` 且为绝对直链。
  - 文件范围: 允许 `xiaozhi-esp32-server/tests/test_sleep_theme_push.py`；验证命令: `pytest tests/test_sleep_theme_push.py`

依赖顺序：T1 → T2（受理依赖下载器去拼装）；T3 与 T1/T2 无耦合；T4/T5 各自依赖对应实现。

## 历史归档：任务工单台账（20261021_sleep-mode 及历轮，master 侧已闭环工作）[converged]

> 合并留痕：以下为 master 侧原 tasks.md 工单台账整体归档（内容原样保留、不再维护）；在途工作以本文开头各需求节为准。

> **测试追溯指针**：本清单验收点中的 `UT-n` 指向 `../specify/integration-test.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

## 20261021_sleep-mode 睡眠模式（embedded2 重写 + 2026-10-22 增轮）

本需求目标：在 embedded2 落地睡眠态——主题可扩展的表盘呈现、服务端音乐流播放、命令与语音/移动端控制面、定时进入与本地配置，并兼容既有服务端协议。

本需求独立验证：host 纯逻辑单测全绿 + 双板构建退出码 0 + QEMU 上「长按进入→切主题→配置/定时→退出→上报抓取」序列跑通（详见 `../specify/quickstart.md`）。

### 准备（依赖与资产）

- [x] T-1 依赖声明与构建登记（2026-10-23：已声明 `espressif/esp_new_jpeg`、登记 `sleep/sleep_fx.c` 与 `sleep/include`、对 `sleep/*.c` 放宽 -Werror；默认板与 `XIAOZHI_BOARD=moe` 双板构建 exit=0）
  - 输入：`main/idf_component.yml`、`main/CMakeLists.txt` 现状；允许改动：上述两文件
  - 输出：`espressif/esp_new_jpeg` 依赖声明生效；`main/sleep/` 源与 `main/sleep/include/` 声明目录登记；非 qemu 板纳入串口控制台源、qemu 板纳入 REPL 扩展源（沿用既有 `MAIN_REPL_SRCS` 条件化模式）
  - 不变量：不新增跨板分支；`main → board_moe → framework` 依赖方向不变；默认 qemu 板构建不受影响
  - 验收点：↔ 跨功能性基线（可构建）
  - 文件范围：允许 `main/idf_component.yml`、`main/CMakeLists.txt`；禁止改框架/板级文件 · owner: 固件
  - 验证命令：默认板与 `XIAOZHI_BOARD=moe` 各构建，退出码 0
  - 依赖：无

- [x] T-2 睡眠资产双槽占位预置（2026-10-23：`main/assets/sleep/0/KEEP.md` 与 `1/KEEP.md` 已预置，未烤入任何主题包；双板构建 exit=0）
  - 输入：构建期资产管线 `main/assets/sleep/`
  - 输出：`main/assets/sleep/0/KEEP.md` 与 `main/assets/sleep/1/KEEP.md` 占位（防格式化丢弃）；**不烤入任何主题包**（主题包运行期由服务端经 download 路由下发后写入对应槽）；删除旧 12 文件烤入口径
  - 不变量：资产中不含任何音频资源；出厂不预制主题（F-1 AC-11 离线纯时钟兜底）；槽目录须出厂预置（运行期禁止 mkdir，仿数字人）
  - 验收点：↔ F-1 AC-9/AC-11、UT-11
  - 文件范围：允许 `main/assets/sleep/`；禁止改其它资产目录 · owner: 固件
  - 验证命令：`du -sb main/assets` 对拍分区容量（睡眠资产仅 KB 级）；构建退出码 0
  - 依赖：board-moe/T-1（分区几何调整）

### 地基（纯逻辑 · host 可测，先写失败用例）

- [x] T-3 动画引擎移植 + 渲染确定性单测 [P]（2026-10-23：`main/sleep/sleep_fx.c`（2186 行）原样移植、`sleep_fx.h` 落 `main/sleep/include/`；host 单测 `test/sleep/test_sleep_fx_render.cc` 4 例全绿——同 t_ms 逐像素一致 + 脏矩形集合稳定 + 时间推进有变化 + 六场景可渲染）
  - 输入：参考工程 `sleep_fx.c/.h`
  - 输出：`main/sleep/sleep_fx.c/.h` 原样移植（纯 C、零 IDF 依赖、`extern "C"` 边界）；host 单测：同 `t_ms` 两次 `sfx_render` 逐像素一致 + 脏矩形集合稳定
  - 不变量：整数运算（无浮点/无 libm）；不引入 IDF/板级头；与场景表改动同步
  - 验收点：↔ F-1 AC-2、UT-1
  - 文件范围：允许 `main/sleep/sleep_fx.c|.h`、`test/sleep/test_sleep_fx_render.cc`；禁止改其它目录 · owner: 固件
  - 验证命令：host CTest 定向用例（编译零板级依赖）
  - 依赖：T-1

- [x] T-4 主题动态发现/下载/热替换管理器 + 单测 [P]（2026-10-23：`main/sleep/sleep_themes.{h,cc}` 纯逻辑——服务端清单解析（含 theme_pack_url）、已下载枚举 Find/Next 循环、CRC32、`.stpk` 归档七条校验、槽路径拼接、离线兜底判定；host 单测 `test/sleep/test_sleep_themes.cc` 7 例全绿。IO 部分（HTTP 下载/写槽/翻槽/NVS）待后续任务接入）
  - 输入：服务端 `/xiaozhi/sleep/list`（含 `theme_pack_url`）、NVS `sleep_theme_slot`（data-model §4）、assets 双槽 `/assets/sleep/0|1/`（T-2）
  - 输出：`main/sleep/sleep_themes.{h,cc}`（`SleepThemeManager`）：`Discover()` 拉清单缓存、`DownloadAndApply(id/url)` 写 standby 槽 + 校验 + `rename` + 翻 NVS 槽 + 重载渲染、`Select(id)`（已下载则切活动主题否则触发下载）、`ApplyPushed(url,id)`（推送入口）、`Find(id)`/`Next(id,step)` 动态枚举、`ActiveResources()` 解析活动槽资源路径；host 单测：清单发现缓存、未知/缺资源回落、下载校验失败保持旧槽、枚举循环、离线纯时钟兜底判定
  - 不变量：主题标识不得硬编码；单条资源缺失退化为静态底图；下载/翻槽仿数字人 `theme_updater`（仅 fopen/fwrite/rename/remove，禁止 mkdir）；热替换不重启睡眠态呈现
  - 验收点：↔ F-1 AC-9/AC-10/AC-11、F-7 AC-1、TP-F40/TP-B15
  - 文件范围：允许 `main/sleep/sleep_themes.*`、`test/sleep/test_sleep_themes.cc` · owner: 固件
  - 验证命令：host CTest 定向用例
  - 依赖：T-2

- [x] T-5 命令解析（JSON/短形式）+ 单测 [P]（2026-10-23：`main/sleep/sleep_command.{h,cc}` + host 单测 `test/sleep/test_sleep_command.cc` 7 例全绿——JSON/短形式等价、取值域边界、坏输入、畸形行拒绝多余 token、应答结构）
  - 输入：命令行（JSON 对象或短形式，行长上限 512）
  - 输出：归一化 cmd+字段；host 单测：4 命令（`volume`/`brightness` 0..100、`timer` 0..1440、`screen` on/off）JSON 与短形式等价对、越界拒绝、坏 JSON/未知 cmd/超长行/控制字符不崩溃
  - 不变量：未知命令与坏输入一律返回错误应答不崩溃；命令集以 spec F-3 为准（不得自行增删）
  - 验收点：↔ F-3 AC-1/AC-4、UT-58~TP-B7
  - 文件范围：允许 `main/sleep/sleep_command.*`、`test/sleep/test_sleep_command.cc` · owner: 固件
  - 验证命令：host CTest 定向用例
  - 依赖：T-1

- [x] T-6 配置持久化与定时进入判定 + 单测 [P]（2026-10-23：`main/sleep/sleep_config.{h,cc}` 纯逻辑——默认值、字段取值域校验、HH:MM 解析边界、定时进入判定（开关/校时/会话态/同分钟去重）；host 单测 `test/sleep/test_sleep_config.cc` 9 例全绿。NVS 读写由 `SLEEP_CONFIG_HOST_BUILD` 屏蔽，待接入框架统一存储）
  - 输入：配置字段（主题/时长 0..1440/亮度 0..100/自动进入 HH:MM/开关）；系统时间
  - 输出：`main/sleep/sleep_config.{h,cc}`（NVS 5 键：`sleep_theme`/`sleep_duration`/`sleep_brightness`/`sleep_auto_enter`/`sleep_auto_hhmm`，默认值抄自 `../specify/data-model.md` §4）、`main/sleep/sleep_sched.{h,cc}`（分钟粒度判定、未校时不触发、会话态跳过、同分钟不重复）；host 单测：写入/读取/缺省兜底、非法值拒绝、时刻边界（`24:00`/`12:60`/非数字）
  - 不变量：定时进入不得打断会话；定时进入与定时退出相互独立；缺失键取默认值（无需数据迁移）
  - 验收点：↔ F-7 AC-1~AC-4、UT-65~TP-B14
  - 文件范围：允许 `main/sleep/sleep_config.*`、`main/sleep/sleep_sched.*`、`test/sleep/test_sleep_config.cc` · owner: 固件
  - 验证命令：host CTest 定向用例
  - 依赖：T-4

### 功能（表盘呈现）

- [x] T-7 表盘管理器：资源加载与双缓冲合成
  - 证据（2026-10-23）：`main/sleep/sleep_dial.{h,cc}` 落地——base_/fb_ 双缓冲（PSRAM、16 字节对齐）、`esp_new_jpeg` 解码 RGB565 360×360、`.fxz` 经 ROM `tinfl` 解压、`sfx_render` 合成、`display_font` 叠加时间文字（底部居中带 y∈[292,340]、字号 32px、`HH:MM`、未校时 `--:--`）；默认板 `idf.py build` exit=0（bin 0x1d4e70，余 39%）
  - 输入：主题标识（T-4）、显示设备条带/子矩形原语
  - 输出：`main/sleep/sleep_dial.{h,cc}`：base_/fb_ 双缓冲（各 259,200 B、16 字节对齐 PSRAM）、JPEG 解码（esp_new_jpeg，RGB565 360×360）、`.fxz` ROM tinfl 解压（PSRAM，`≤0.5MB`）、引擎合成、时间文字叠加（display_font，底部居中带 y∈[292,340]、字号 32px、`HH:MM` 24 小时制、未校时占位）
  - 不变量：解码/解压失败即该主题静态底图或呈现失败、不崩溃、不影响当前界面；资源常驻 PSRAM
  - 验收点：↔ F-1 AC-1/AC-3/AC-5/AC-8、UT-18/TP-F3
  - 文件范围：允许 `main/sleep/sleep_dial.*`；禁止改框架显示抽象 · owner: 固件
  - 验证命令：默认板构建 + QEMU 运行观测首帧（切换 ≤3s）与跨分钟文字更新
  - 依赖：T-3、T-4

- [x] T-8 渲染任务与送显循环
  - 证据（2026-10-23）：`sleep_dial.cc` 内 `sleep_fx` 任务（prio 2 / core 0 / 栈 8192 / 默认 66ms，`SetFrameRate` 5..30 夹紧）；每帧「合成 → 脏矩形并集 → `PushInFlight()` 避让 → `BlitStrip(union)` + `FlushFrameRect(union)`」；不可见 / 熄屏经 `ulTaskNotifyTake` 休眠，`Stop` 只置标志不删任务（消除自删竞态），首帧 `full_redraw_` 整屏推送。稳态帧率与帧间隔实测留 T-17（QEMU 观测）
  - 输入：表盘管理器（T-7）、显示设备 `PushInFlight()`
  - 输出：`sleep_fx` 渲染任务（prio 2 / core 0 / 栈 8192 / 默认 66ms 帧间隔、内部可调 5..30）；每帧：合成 → 脏矩形并集（相邻合并）→ `PushInFlight()` 避让 → `BlitStrip(union)` + `FlushFrameRect(union)`；不可见/熄屏时任务通知休眠
  - 不变量：优先级低于音频任务（4/8）与数字人（3）；熄屏停动画、亮屏恢复；每帧只推一次并集区域
  - 验收点：↔ F-1 AC-2/AC-7、TP-F2/TP-P1
  - 文件范围：允许 `main/sleep/sleep_dial.cc` · owner: 固件
  - 验证命令：QEMU 运行期帧计数与帧间隔日志统计（稳态 ≥10fps）
  - 依赖：T-7

### 功能（状态机与应用编排）

- [x] T-9 SleepApp 应用接口与生命周期
  - 证据（2026-10-23）：`main/sleep/sleep_app.{h,cc}` + `main/include/application.h` / `main/application.cc` / `main/CMakeLists.txt`——`State()`=睡眠二级态；`Init`（music 订阅 + 1s 节拍 + 配置加载 + MCP 注册）、`Start`（表盘上屏 + 起倒计时 + 上报 playing/start）、`Pause`（隐藏 + 停动画 + 停节拍并**记账剩余**，会话保留）、`Resume`（恢复，定时不重置，F-4 AC-8）、`Stop`（收摊）、`ExitSleep(reason)` 幂等（`entered_` 判据：清音频残留 + 上报 stopped + 投 kSleepExit）、`Execute`（四条命令分发）；应用入口已 `Register(app::kSleepMode, &sleep_app_)`；默认板构建 exit=0（bin 0x1df240，余 38%）
  - 输入：`Application` 抽象接口、`AppManager`、`GetBoard()` 设备取用
  - 输出：`main/sleep/sleep_app.{h,cc}`：`State()`=睡眠二级态、`Init`（建表盘/注册工具/订阅/起控制台任务/建定时器）、`Start`（按当前主题上屏）、`Pause`（隐藏+停动画+清队列请求）、`Resume`、`Stop`；应用入口注册到睡眠二级态；退出路径 `ExitSleep(reason)` 幂等
  - 不变量：进入时原前台应用暂停、数字人交还画面，表盘独占屏幕；退出无残留；重复退出不重复上报/不二次迁移；退出必清解码/播放队列
  - 验收点：↔ F-4 AC-1~AC-7、UT-30~TP-F22
  - 文件范围：允许 `main/sleep/sleep_app.*`、`main/application.cc`（注册与装配）、`main/CMakeLists.txt` · owner: 固件
  - 验证命令：默认板构建 + QEMU 状态迁移与呈现序列观测
  - 依赖：T-7、T-8、framework/T-1（输入语义）

- [x] T-10 状态机迁移规则增量
  - 证据（2026-10-23）：`main/include/app_events.h` + `main/app_events.cc` 增 `kSleepEnter`/`kSleepExit` 与 `ToString()`；`main/state/app_state_machine.cc` 增迁移规则——运行**一级态**守卫（配网/绑定/启动下进入意图被忽略）、`g_sleep_saved` 记进入前二级态（会话态进入记 kClock，CHK-3）、退出回 saved、已在睡眠态收 kSleepEnter 保持；`WakeTargetState` 拆来源：唤醒词（物理）在睡眠态退出、板级 `kVoiceListening` 在睡眠态**保持**（F-6 AC-2）、睡眠态 `kScreenToggle` 保持。构建 exit=0
  - 偏差：① `saved_running` 以**文件内静态量** `g_sleep_saved` 承载（T-10 文件范围不含 `app_device_context.h`，新增字段会越界）；② 板级 `kSleepToggle` 分支待 framework/T-1 落地后接线（框架 `Board::EventId` 现无该项）
  - 输入：板级 `kSleepToggle`（framework/T-1）、应用域 `kSleepEnter`/`kSleepExit`
  - 输出：`main/state/app_state_machine.cc` 迁移规则：运行二级态 ⇄ 睡眠态（`saved_running`，会话态进入记 kClock）、睡眠态 `kVoiceListening` 保持（改判）、睡眠态 `kScreenToggle` 保持、定时进入投 kSleepEnter；`main/include/app_events.h` 与 `app_events.cc` 增 `kSleepEnter`/`kSleepExit` 与 `ToString()`
  - 不变量：唤醒词在睡眠态仍按既有规则回 kClock；非运行一级态（配网/绑定/启动）入口被守卫忽略
  - 验收点：↔ F-4 AC-1、F-6 AC-4、F-7 AC-2/AC-3、TP-F17/TP-F47
  - 文件范围：允许 `main/state/app_state_machine.cc`、`main/include/app_events.h`、`main/app_events.cc`；禁止改框架状态层 · owner: 固件
  - 验证命令：默认板构建 + QEMU 迁移序列观测（含会话态到点跳过）
  - 依赖：framework/T-1、T-6

### 功能（外部协议面与音频）

- [x] T-11 MCP 工具注册与受理（原协议 + 新增工具）
  - 证据（2026-10-23）：`main/sleep/sleep_app.cc::RegisterMcpTools` 注册 6 个工具——`self.sleep.start`（user_only：url 必填 http(s)、duration 0..1440 默认 0、受理应答 `{"accepted":true,"message":"睡眠模式受理，资源准备中"}`）、`self.sleep.stop`（user_only：`{"accepted":true}`）与旧工程逐字一致；新增 `self.sleep.enter`/`self.sleep.exit`/`self.sleep.config`/`self.sleep.scene`（普通工具，进工具集合，F-5 AC-10/AC-11/AC-12）；配置 6 键 NVS 持久化（`sleep_theme`/`sleep_duration`/`sleep_brightness`/`sleep_auto_enter`/`sleep_auto_hhmm`/`sleep_theme_slot`）；host 用例 `test/sleep/test_sleep_scene_map.cc` 4 例全绿（sleep 组 5/5）；默认板构建 exit=0（bin 0x1df240）
  - 偏差：① 固件 `CONFIG_COMPILER_CXX_EXCEPTIONS=n` 且 MCP 层在 ESP_PLATFORM 下**不捕获异常**，故参数非法改为返回错误文本（不 `throw`），语义与旧工程「抛工具错误」等价；② 场景映射纯函数 `SceneIdFromManifestUrl` 落于 `main/sleep/sleep_themes.{h,cc}`（`sleep_app.cc` 带 IDF 依赖无法进 host 构建，放同组件纯逻辑模块以便单测）；③ `self.sleep.config` 的 `auto_enter` 为布尔，MCP 层无「未传」哨兵，缺省值 false 即「关闭自动进入」（其余字段以 -1 / 空串表达「不改」）；④ `self.sleep.scene` 的相对步进依赖「已下载主题」枚举，集合尚未构成（T-20 后接续），如实返回不可用文案
  - 输入：MCP 消息调用（服务端直调/云端调用）
  - 输出：`self.sleep.start`（url 必填 http(s)、duration 0..1440 默认 0）与 `self.sleep.stop` 原样注册（user_only）；新增 `self.sleep.config`（theme/duration/brightness/auto_enter/auto_enter_hhmm 全可选）、`self.sleep.enter`/`self.sleep.exit`/`self.sleep.scene`（普通工具，进工具集合）；受理即应答 `{"accepted":true,...}`；场景标识自 url 推导，未知回落 `rain`
  - 不变量：原两工具名/参数/取值范围/应答结构逐字不变；参数非法抛工具错误；配置工具逐字段校验（非全有全无）
  - 验收点：↔ F-5 AC-1~AC-4、AC-10~AC-12、UT-36/TP-F41/F42/F43
  - 文件范围：允许 `main/sleep/sleep_app.*`（工具注册与处理）、`test/sleep/test_sleep_scene_map.cc` · owner: 固件
  - 验证命令：host CTest 映射/回落用例 + QEMU 模拟云端调用观测
  - 依赖：T-9、T-6

- [x] T-12 状态上报（全入口自动同步）
  - 证据（2026-10-23）：`main/sleep/sleep_app.cc` 内 `SendState(state, reason)` 按 §1.5 组包（state/scene_id/reason 三字段，格式与旧工程逐字一致），全入口自动触发——Start=playing/start、Resume=playing/resume、Pause=paused/wake、ExitSleep=stopped(reason)、scene 工具切场景=playing/start（scene_id 更新）；发送出口由 `main/application.cc` 绑定到 `XiaozhiApp::SendMcpMessage`（`main/xiaozhi/include/xiaozhi_app.h` 已由 private 提为 public，即 §1.6 要求的「公有发送封装」）；出口未就绪时丢弃并记日志、不阻塞迁移。默认板构建 exit=0（bin 0x1e1a00，余 37%）
  - 输入：SleepApp 状态变化、发送出口注入（应用入口绑定 MCP 消息发送封装）
  - 输出：`notifications/sleep-state-changed` 报文（state/scene_id/reason 三字段，格式抄自 `../specify/xiaozhi-esp32-embedded2-api.md` §1.5）；全入口触发：进入 playing/start、切主题 playing(scene 更新)、退出 stopped(button|manual|timeout|error)、唤醒 paused/wake、恢复 playing/resume
  - 不变量：报文格式与旧工程逐字一致；发送出口未就绪时丢弃并记日志、不阻塞状态迁移；重复退出不重复上报
  - 验收点：↔ F-5 AC-8、UT-10
  - 文件范围：允许 `main/sleep/sleep_app.*`、`main/application.cc`（sender 绑定）、`main/xiaozhi/xiaozhi_app.cc`（公有发送封装）· owner: 固件
  - 验证命令：QEMU 上行报文抓取断言（三字段完整）
  - 依赖：T-9

- [ ] T-13 音乐流接收与音频按 route 分流（独立睡眠管线）
  - 输入：`music` 类型消息订阅、下行 v3 路由帧（route = `kAudioRouteSleepMusic`，由 xiaozhi-server F-2 打标）
  - 输出：`music start` → `SleepApp::Start` 内 `channel.SubscribeAudio(kAudioRouteSleepMusic, sink)` 注册独立睡眠音频管线（route 0 对话下行由 `xiaozhi_protocol.cc` 照常监听）；`music stop` → `UnsubscribeAudio` + 清睡眠管线解码队列；transport 层 `message_channel.cc::OnData` 按 route 匹配分发（既有机制，无需改通道）；SleepAudioSink handler 收到整帧后 `ParseAudioFrame` 取净荷入解码队列
  - 不变量：route 0 对话下行不受影响；退订该 route 即 duck 静默、不争用 codec_；音频重操作只在睡眠管线任务内；两管线由 route 订阅状态保证互斥
  - 验收点：↔ F-2 AC-1~AC-6、UT-8~TP-F12/UT-15
  - 文件范围：允许 `main/sleep/sleep_app.*`（SleepAudioSink + SubscribeAudio 订阅）、`main/application.cc`（路由装配）· owner: 固件
  - 验证命令：QEMU 运行观测按 route 分流互斥（服务端可达时）；不可达记为条件项
  - 依赖：xiaozhi-service/T-1（TTS 守卫）、framework（audio_route.h 新增 `kAudioRouteSleepMusic`）、xiaozhi-server/T-4（音乐帧打路由）

- [ ] T-14 输入转译（手势 + 虚拟板等价输入）
  - 输入：板级 `kSleepToggle`/`kVoiceListening` 事件；虚拟板 REPL 扩展（`sleep` 前缀：long/click 与参数命令转 `Execute`）
  - 输出：长按进入/退出、睡眠态单击下一主题（末个回首个）、非睡眠态单击保持唤起语义；虚拟板同源实现（`ToggleFromInput`/`NextSceneFromInput`）
  - 不变量：启动态/配网态手势不触发睡眠；两通道行为一致；语音/移动端入口不在本任务（见 T-11）
  - 验收点：↔ F-6 AC-1~AC-5、UT-44~TP-F37
  - 文件范围：允许 `main/sleep/sleep_app.*`、`main/sleep/sleep_repl.cc`（qemu 条件源）、`main/CMakeLists.txt` · owner: 固件
  - 验证命令：QEMU REPL 序列注入观测状态迁移
  - 依赖：T-9、framework/T-1

- [ ] T-15 串口命令通道（非 qemu 板）
  - 输入：USB Serial/JTAG stdin 整行
  - 输出：`main/sleep/sleep_console.{h,cc}`：非阻塞读行（行长上限 512 截断）→ `Execute`（T-5）→ 打印 `@DC {json}`；任务 prio 2 / core 0 / 栈 4096 / 30ms 轮询
  - 不变量：仅封装 IO，逻辑全在命令解析；坏输入不崩溃；与 REPL 通道行为一致
  - 验收点：↔ F-3 AC-7、UT-29
  - 文件范围：允许 `main/sleep/sleep_console.*` · owner: 固件
  - 验证命令：默认板（qemu 不启用本源）构建退出码 0；`XIAOZHI_BOARD=moe` 构建退出码 0
  - 依赖：T-5

- [ ] T-19 睡眠音频独立管线模块（SleepAudioSink）
  - 输入：`SubscribeAudio(kAudioRouteSleepMusic, handler)` 交付的整帧（含 v3 路由帧头）、SleepApp 活动态
  - 输出：`main/sleep/sleep_audio.{h,cc}`（`SleepAudioSink`）：以 `SubscribeAudio(kAudioRouteSleepMusic, handler)` 注册、handler 内 `ParseAudioFrame` 取净荷入自有解码队列 + Opus 解码（esp_audio_codec，仅在管线任务内调用）+ 播放循环写 `codec_`；退订该 route（`UnsubscribeAudio`）即自然停止输出（duck）；`Stop()` 清队列
  - 不变量：与 Xiaozhi route-0 对话下行物理为两条管线、共享 DAC，但由 route 订阅状态保证互斥、不并发写 codec_；音频重操作只在管线任务内；栈 ≥24KB 对齐既有 opus 解码纪律（mem ID 74142433）
  - 验收点：↔ F-2 AC-1~AC-6、UT-15
  - 文件范围：允许 `main/sleep/sleep_audio.*` · owner: 固件
  - 验证命令：QEMU 运行观测两态互斥播出（睡眠态解码计数增长、对话态无睡眠输出）；不可达记为条件项
  - 依赖：T-13

- [ ] T-20 服务端 `update_sleep_theme` 推送处理
  - 输入：`xiaozhi` 类型消息 `{"type":"xiaozhi","action":"update_sleep_theme","url":...,"id":...}`（服务端经 xiaozhi-server/T-2 下发）
  - 输出：`XiaozhiApp::OnXiaozhiThemeMessage` 在既有数字人 `action=update` 分支外新增 `action==update_sleep_theme` 分支 → `sleep->UpdateTheme(url)`（即 SleepThemeManager::ApplyPushed）；热替换后若处于睡眠态则对应主题即时生效
  - 不变量：报文结构沿用 `textUtils.send_xiaozhi` 同款（仿数字人）；url 非法/下载失败仅告警保持当前主题、不中断睡眠态；不改动 `textUtils`
  - 验收点：↔ F-1 AC-10、F-5 AC-13、UT-12
  - 文件范围：允许 `main/xiaozhi/xiaozhi_app.cc`（分支新增）、`main/sleep/sleep_app.*`（UpdateTheme 桥接）、`main/sleep/sleep_themes.*`（ApplyPushed）· owner: 固件
  - 验证命令：QEMU 模拟推送 + 运行观测热替换与不重启生效
  - 依赖：T-4、xiaozhi-server/T-2

- [ ] T-21 动画场景定义动态化（引擎内置六场景 → 随主题包下发）
  - 输入：T-3 实现中发现的**设计缺口**——引擎 `sleep_fx.h` 以六个内置函数硬编码场景表（`sfx_scene_fireplace/ocean/purr/cafe/forest/rain`），新增主题须在引擎内新增 C 函数并重新烧录，与 F-1 AC-9「主题由服务端下发动态发现、不预制不硬编码、无需改代码」冲突（当前仅移植到"资源可下载、场景逻辑内置"的中间态）
  - 输出：① 引擎增场景解析入口（如 `sfx_scene_parse(sfx_scene_t*, const uint8_t* blob, uint32_t size)`），从主题包内的场景描述块解析效果与坐标；② 主题包 `.stpk` 增「场景定义」条目（或在 `.fxz` 内增 `SCEN` chunk），服务端打包工具同步产出（xiaozhi-server 缺口，见 data-model §5.4）；③ `SleepThemeManager` 解包时一并加载场景定义，`Find/Next` 按已下载主题动态枚举
  - 不变量：引擎保持纯 C 整数运算、零 IDF 依赖、host 可单测（渲染确定性锁不回归）；内置六场景可作为无包时的出厂回退保留，但不得作为唯一来源
  - 验收点：↔ F-1 AC-9/AC-10、UT-11
  - 文件范围：允许 `main/sleep/sleep_fx.c`、`main/sleep/include/sleep_fx.h`、`main/sleep/sleep_themes.*`、`test/sleep/`；另需同步 `../specify/data-model.md` §5 与 `../specify/xiaozhi-esp32-embedded2-api.md` §3 · owner: 固件
  - 验证命令：host CTest 定向用例（新增场景解析用例）+ 双板构建 exit=0
  - 依赖：T-3、T-4

### 服务端子工程（xiaozhi-esp32-server）

> 接口契约见 `../specify/xiaozhi-esp32-server-api.md`；资源托管与打包见 `../specify/data-model.md` §6；验证见 `../specify/quickstart.md` §5。

- [x] S-1 `/xiaozhi/sleep/list` 扩展 `theme_pack_url`（2026-10-23：`sleep_handler.py` 新增 `_get_sleep_base_url()`——scheme+host 取 `get_vision_url`（缺 scheme 补 `//` 解析、host 缺省回落 `get_local_ip()`）、端口取 `server.http_port`（缺省回落 vision_url 端口再 8003）、路径固定 `/xiaozhi/sleep/download`；即日实测修复「路径替换不命中/端口错配」两点并固化测试；2026-10-23 晚 plan/tasks 描述按 as-built 回写对齐代码），`handle_list` 每项补 `theme_pack_url = {base}/download/{scene_id}/`；验收 ↔ F-1 AC-2 / UT-75）
- [x] S-2 工具 `update_sleep_theme` 新增（2026-10-23：新增 `plugins_func/functions/update_sleep_theme.py`，纯函数 `is_valid_theme_url` 便于单测；内部 `conn.loop.create_task(send_xiaozhi(conn, url, action="update_sleep_theme"))`；验收 ↔ F-1 AC-1/AC-3、F-5 AC-13 / TP-SV2/TP-SV3）
- [x] S-3 睡眠音乐帧路由标记（2026-10-23：`sleepMusicPump.py` 定义 `SLEEP_MUSIC_ROUTE_ID = 2`，起播突发与实时 paced 两处改 `build_audio_frame(pkt, SLEEP_MUSIC_ROUTE_ID)`，替换裸发；顺带修复裸帧在 `audio_route=True` 协商下被设备丢弃的既有问题；验收 ↔ F-2 AC-1/AC-2/AC-3 / UT-6）
- [x] S-4 服务端单测（2026-10-23：`tests/test_sleep_theme_push.py` 21 例全绿——工具注册/url 校验/报文结构/路由帧/voice 不回归；服务端**全量 pytest 155 passed** 无回归；验收 ↔ TP-SV1~TP-SV5）
- [x] S-5 主题包资源托管就位（2026-10-23：六场景 `sleep_<id>.jpg` + `.fxz` + `.fx`（源，供 T-21）已从参考工程 `sleep-os/assets/` 同步至 `data/sleep/<id>/`，`index.json` 登记六项（id/name/path/cover）；rain 旧资源（`clock.bin`/`rain.gif`/`rain.mp3`/`manifest.json`）保留不动；已验：清单 6 项、资源文件全就位、`_get_sleep_base_url()` 推导 = `http://192.168.1.3:8003/xiaozhi/sleep/download`）
- [ ] S-6 打包工具 `tools/sleep/pack_sleep_theme.py`（`struct`+`zlib` 零三方依赖；七条自校验：magic/version/count/条目 CRC/成对/整包 CRC/长度；容量上限单场景 1 MB、整包 2 MB 显式报错；含 `tests/test_sleep_pack.py`；验收 ↔ F-1 AC-10；文件范围：允许 `tools/sleep/`、`tests/`）
- [ ] S-7 场景定义随包下发（载体形态待设备端 T-21 定稿后回写 `../specify/data-model.md` §6.2；验收 ↔ F-1 AC-9）

服务端子工程依赖：S-1 → S-5 → S-6 → S-7（S-7 另依赖 sleep/T-21）。

### 收尾（验证与加固）

- [ ] T-16 host 测试聚合与 CTest 登记
  - 输入：T-3/T-4/T-5/T-6/T-11 的定向用例
  - 输出：`test/sleep/` 用例目录与构建登记；全量 host 用例可一键运行
  - 不变量：纯逻辑零板级依赖；新增用例不得降低既有 host 测试通过率
  - 验收点：↔ 跨功能性基线（可测性）、UT-1/TP-F40~F42
  - 文件范围：允许 `test/sleep/` 及其构建文件 · owner: 固件
  - 验证命令：host CTest 全绿
  - 依赖：T-3、T-4、T-5、T-6、T-11

- [x] T-17 QEMU 端到端实测（2026-10-25：由「运行观测」升级为自动化 UT，见 T-22）
  - 输入：`../specify/quickstart.md` §4/§4.5 序列
  - 输出：观测记录（进入/切主题/配置/定时进入/退出/上报抓取/越界拒绝/主题扩展）
  - 不变量：观测不全不得判 PASS；服务端不可达项记 SKIPPED 不判 FAIL
  - 验收点：↔ UT-9~TP-F49
  - 文件范围：允许观测记录与日志；禁止为通过观测放宽断言 · owner: 固件
  - 验证命令：QEMU 运行 + 上报抓取断言
  - 依赖：T-9~T-15

- [ ] T-18 双板构建与既有能力回归
  - 输入：全部实现
  - 输出：默认板与 moe 板构建退出码 0；时钟/唤醒/数字人/会话/OTA/配网冒烟不回归
  - 不变量：不得新增跨板分支；不得破坏既有二级态与迁移规则
  - 验收点：↔ 跨功能性基线（可构建/不回归）
  - 文件范围：允许构建配置与实现文件；禁止改既有组件规格外的行为 · owner: 固件
  - 验证命令：两板 `idf.py build` + 既有冒烟用例
  - 依赖：T-16、T-17

可并行组：{T-3, T-4, T-5, T-6}（纯逻辑，文件不重叠）；{T-19, T-20, T-21} 可分别与 T-13/T-4 并行但须待其完成；依赖顺序：T-1 → T-2 → {T-3,T-4,T-5,T-6} → T-7 → T-8 → T-9 → {T-10, T-11, T-12, T-13, T-14, T-15} → {T-19, T-20, T-21} → T-16 → T-17 → T-18

## 2026-10-25 增轮：睡眠播放 littlefs 重启复盘 + 服务端 music 契约修复

本增轮由「移动端点睡眠播放按钮 → 固件重启」现场复盘驱动，分两侧落地。

- [x] T-22 睡眠播放 littlefs 并发安全（embedded2）
  - 输入：现场崩溃栈 `SleepDial::ReadAsset → FileBackend::Open → lfs_file_opencfg_ → lfs_mlist_remove`（`LoadProhibited`，2026-10-25）
  - 根因：① `FileBackend` 单例仅一个 `fp_`，两流（如 `SleepDial::ReadAsset` 事件任务 与 `theme_loader/theme_updater/clock_skin`）交错 Open 即句柄互串 / 提前 `fclose`；② littlefs 单 `lfs_t` 无内置锁，多路径并发撕裂 mlist
  - 修复：`file_backend.h/cc` 新增 `FileHandle`（RAII 独立句柄，禁拷贝可移动）+ `ScopedFileLock`；`storage_file_lock.h` 新增 C 接口 `framework_storage_file_lock/unlock`（供 `theme_loader.c` 用）；`theme_updater.cc` 下载长流程不持锁、每次触碰 lfs 的 stdio 调用各自临界区；`clock_skin.cc` `LoadContainer` 全程持锁；`storage.cc` `Init` 加互斥防双注册；`sleep_dial.cc` `Run()` 改睡眠不持锁（原持锁休眠饿死低优先级调用者）
  - 不变量：所有 littlefs VFS 访问经全局互斥串行化；`FileHandle` 禁拷贝可移动；下载/解析等长流程不持锁
  - 验收点：↔ UT-20（资源缺失降级不崩）/ F-1 AC-5 / F-4 AC-1
  - 文件范围：`components/framework/storage/**`、`main/sleep/**`、`main/digital_human/theme_loader.c`、`main/digital_human/theme_updater.cc`、`main/clock/clock_skin.cc`
  - 验证命令：`test/boot/run_dh_render_ut.sh`（QEMU 实测 12/12，含 T3 句柄隔离 / T4 并发零差错+堆完好 / T5 Init 幂等）+ 主构建 exit=0

- [x] T-23 服务端 sleep 接口测试到位 + 嵌入式 QEMU 真实测试
  - 服务端（xiaozhi-esp32-server）每个接口测试到位：`tests/test_sleep.py`（36 用例）+ `tests/test_sleep_theme_push.py`（16 用例）全绿。覆盖 list/download/asset/play/stop/status/转码泵 各分支；新增：
    - `test_sleep_list_music_fields`：list 每项带 `music/music_url/has_music`（rain 可播、其余 5 场景为 None/False）
    - `test_sleep_play_scene_manifest_missing`：`SCENE_MANIFEST_MISSING`（目录存在但无 manifest.json）
    - `test_sleep_play_music_file_missing` 精确为 `MUSIC_NOT_FOUND`（原 INVALID_PARAM 细分）
  - 真实 HTTP 联调（`curl` 直连本地 server）：list 已下发 music 字段、download/asset 200、穿越 404、play/status 鉴权 UNAUTHORIZED 行为正确
  - 嵌入式 QEMU 真实测试：`main/test/test_sleep_dial_qemu.cc` 5 用例（T1 资源缺失降级+lfs 可用 / T2 SleepApp 全链路 / T3 FileHandle 句柄隔离 / T4 并发 littlefs 零差错+堆完好 / T5 Init 幂等）随 `run_dh_render_ut.sh` 真实在 QEMU 固件内运行，12/12 PASS（两轮复跑稳定）
  - 联合联调现状（如实记录）：本环境 QEMU 实例未注册到本地 server（WS 无设备连接记录、`.config.yaml` 无默认账号），故 server→MCP→设备 的实时下发无法在本环境触发；该路径由 pytest 的「设备分支」用例（DEVICE_OFFLINE/NO_DEVICE/下发 MCP/stop）覆盖，设备侧受理由 QEMU UT 覆盖，两端契约经 list 字段对齐（向后兼容新增 music 字段）
  - 文件范围：`xiaozhi-esp32-server/core/api/sleep_handler.py`、`xiaozhi-esp32-server/tests/test_sleep.py`
  - 验收点：↔ TP-F5 / TP-F17 / TP-F18
  - 验证命令：`/home/leiyf/.conda/envs/esp/bin/python -m pytest tests/test_sleep.py tests/test_sleep_theme_push.py -q` + `bash test/boot/run_dh_render_ut.sh`

- [x] T-24 服务端「场景清单缺少 music 字段」根因修复（xiaozhi-esp32-server）
  - 现场：移动端点睡眠播放 → server `/xiaozhi/sleep/play` 报 `场景清单缺少 music 字段`（INVALID_PARAM）
  - 根因：`data/sleep/` 下 6 个场景（fireplace/ocean/purr/cafe/forest 等）仅托管 `jpg/fxz`，**缺 `manifest.json`（因而无 music 字段/音乐文件）**；仅 `rain` 完整。且 list 接口原本不下发 music 信息，调用方无法预判
  - 修复：`_resolve_music()` 解析音乐并校验文件存在（防 manifest 指到不存在文件）；list 每项新增 `music/music_url/has_music`；play 报错精确化三类：`SCENE_MANIFEST_MISSING`（无 manifest.json）/ INVALID_PARAM（清单缺 music 字段）/ `MUSIC_NOT_FOUND`（音乐文件不存在）
  - 不变量：list 字段向后兼容（新增字段旧设备忽略）；play 对不可播场景不下发 MCP
  - 验收点：↔ xiaozhi-server F-4（play 契约）/ F-1（list 扩展）
  - 文件范围：`xiaozhi-esp32-server/core/api/sleep_handler.py`、`data/sleep/*`
  - 验证命令：`pytest tests/test_sleep.py`（含 music 字段/三类错误用例）+ 真实 HTTP list 已返回 `has_music`
跨组件依赖：board-moe/T-1（分区几何）、board-moe/T-2（PWM 背光）、framework/T-1（输入语义）、framework（audio_route.h 新增 `kAudioRouteSleepMusic` 常量）、xiaozhi-service/T-1（TTS 守卫）、xiaozhi-server/T-1（`/xiaozhi/sleep/list` 扩展）、xiaozhi-server/T-2（`update_sleep_theme` 推送）、xiaozhi-server/T-4（睡眠音乐帧路由标记 `kAudioRouteSleepMusic`）

## 20261030_sleep-delivery-gap（失眠模式下发问题排查 + 纯时钟兜底）

排查结论（现场日志 → 根因，均为**功能未实现**、非回归）：
- 现象 ① `SleepDial: 资产不存在: /assets/sleep/0/sleep_rain.jpg` → `场景 'rain' 呈现失败（资源缺失/损坏）：保持当前界面`
  - 根因：设备 `/assets/sleep/<slot>/` 无任何主题资源 —— `SleepApp::Start` 缺设计关键调用链要求的
    `EnsureResources(scene)`，且 `SleepThemeManager` 只落地纯逻辑（T-4 证据行自述「IO 部分（HTTP 下载/
    写槽/翻槽/NVS）待后续任务接入」），主题包从未下载。
- 现象 ② `FW-MSG: 下行语音 route=2 无监听者，忽略`
  - 根因：服务端 S-3 已按 `SLEEP_MUSIC_ROUTE_ID=2` 打标发帧，设备侧从未 `SubscribeAudio(kAudioRouteSleepMusic, sink)`：
    常量 `kAudioRouteSleepMusic` 在 `audio_route.h` 不存在、`SleepAudioSink`（`main/sleep/sleep_audio.*`）缺失；
    通道按 route 无人订阅即丢弃（设计如此）。

- [x] T-25 无主题包时纯时钟兜底呈现（补 F-1 AC-11）
  - 输入：`SleepDial::Show()` 返回 false（底图缺失/解码失败，F-1 AC-5）
  - 输出：`SleepDial::ShowClockOnly()`（占位底图 + 时间文字、无动画）；`SleepApp::ShowDial()` 在 Show 失败后
    转调它 —— 睡眠态仍进入并继续计时，不再停留进入前界面；`Hide()/Stop()` 清兜底态，`Show()` 成功即自动恢复主题呈现
  - 不变量：AC-5 不回归 —— `Show()` 仍「失败返回 false、不切 scene_」（既有 QEMU 用例 T1 即该语义的回归锁）；
    AC-11 与 AC-5 分层归位（Show 判场景呈现成败、ShowDial 管睡眠态呈现兜底）；兜底态不改写 scene_/slot_
  - 验收点：↔ F-1 AC-11（并守 AC-5 不回归）
  - 文件范围：`main/sleep/sleep_dial.{h,cc}`、`main/sleep/sleep_app.cc`、`main/test/test_sleep_dial_qemu.cc`、
    `main/test/test_dh_render_preview_qemu.cc`（用例注册）· owner: 固件
  - 验证命令：`bash test/boot/run_dh_render_ut.sh` —— QEMU 实测 T6 PASS（底图区整行像素均匀且非黑、时间文字带
    有字形且随内容更新差异像素 712、送显计数 1→3）；T1（AC-5 回归锁）仍 PASS
  - 偏差：UT 不经 `App::Init`，时间文字依赖的矢量字体须在用例内自行 `DisplayFontLoadFromFile("/assets/font/font_latin.ttf", 40)`
    （同生产口径），否则 `g_display_font` 为空、`font_has_glyph` 恒 false 导致文字不落像素（首轮误判源于此，已修）
- 待推进（本批 20261030 排查已确认根因，按 ①→②→③ 顺序**接续执行**；任务编号沿用既有 T-13/T-19/T-4/T-20/T-21，不另建，但状态置为待执行并立即接续，不再停留在「后续批次」标注）：
  - ② 音乐管线（消现象 ② `route=2 丢弃 / 音乐无声`）：T-13（route 分流 + `SleepApp::Start` 内 `SubscribeAudio(kAudioRouteSleepMusic, sink)`）+ T-19（`SleepAudioSink`：Opus 解码 + 解码队列 + 播放任务，栈 ≥24KB）。
    - 偏差（用户拍板，见 §1.7 变更记录）：`kAudioRouteSleepMusic` 常量落点由 T-13 原文件范围「framework `audio_route.h`」改为 **`main/sleep/` 内**（拟 `sleep_audio.h`，值 2），符合 REQ-11「通道层不内置业务名称」；T-13 文件范围据此修正为 `main/sleep/sleep_audio.{h,cc}` + `main/sleep/sleep_app.cc`（移除 `main/application.cc` 路由装配，常量不再需要框架层装配）。
  - ③ 资源下载 IO（消现象 ① `背景图缺失`）：T-4 遗留 IO（HTTP 下载 `.stpk` / 写 standby 槽 / 翻槽 / NVS）+ T-20（`update_sleep_theme` 推送受理）+ T-21（动画场景随包下发动态化；另依赖服务端 S-6/S-7）。
  - 本批（T-25）仅落地 ①；② ③ 的接续在后续批次按各自契约推进，每条任务完成时回填证据并勾选。
- 决策留痕（用户拍板）：`kAudioRouteSleepMusic` 常量**不放** `framework/message/include/audio_route.h`
  （该层注释明确「本层不内置任何业务名称（REQ-11）」），改在 `main/sleep/` 内定义（拟 `sleep_audio.h`，值 2）；
  与设计份 §1.7 原文（"设备 components/framework/message/include/audio_route.h 新增常量"）不一致，已在设计份记偏差。
- 既有失败基线（非本批引入）：`run_dh_render_ut.sh` 中数字人 seam 两例
  （`sleep_mode_render_task_stops_and_heap_intact_on_release` / `..._keeps_rendering_when_not_released`）
  在本批改动前即 FAIL（基线 17 Tests 2 Failures 已复现），失败信息为「seam 未跑起 dhuman_render_task」；
  其依赖的 `main/digital_human/digital_human.cc` 有他人在途未提交改动，与本批文件无交集，留待单独排查。

## 20261028_specs-rewrite
- [x] 落盘结构重写：`spec/`+`plan/` → `specify/`（spec.md / checklists.md / design.md / data-model.md / quickstart.md / integration-test.md / xiaozhi-esp32-embedded2-api.md（自 embedded2-api.md 改名）/ xiaozhi-esp32-server-api.md（自 xiaozhi-server-api.md 改名）/ xiaozhi-esp32-mobile-ui.md（自 mobile-ui.md 改名））；unittest.md 按 IP/IT 改写；api/ui 前缀统一为子工程目录全名；引用路径全部改写；内容与判据零变更。
- 说明：review/review.md 与 .loop-state.json 为本次补建（原组件均无）；spec 头部 status 由 draft 校正为 implementing（依据见快照）；20261021_sleep-mode_report.md 与 changes 台账不一致，先前已移入 review/appendix_* 留档。
- [x] 旧目录核验后删除（文件均被 git 跟踪，历史可查）。

## 2026-11-01 增轮：睡眠主题资源运行期下载落地（背景图缺失修复）

触发：现场现象「睡眠模式中背景图片没显示出来」——日志 `SleepDial: 资产不存在: /assets/sleep/0/sleep_rain.jpg` → `场景 'rain' 呈现失败（资源缺失/损坏）`。

根因（与 20261030 增轮现象①同源）：设备端**从未把主题资源下载落盘**——T-4 只落地纯逻辑（其证据行自述「IO 部分（HTTP 下载/写槽/翻槽/NVS）待后续任务接入」），故睡眠态只能走 T-25 的纯时钟兜底；服务端侧资源与路由均已就位（六场景 `sleep_<id>.jpg`/`.fxz` 齐备且符合 §5.2 格式，`GET /xiaozhi/sleep/download/{scene_id}/{filename}` 可按「场景 + 文件名」取件），缺的是设备端下载落地。

- [x] T-26 设备端主题资源运行期下载 + 到货热替换（embedded2）
  - 输入：睡眠态呈现时活动槽缺该场景底图（`/assets/sleep/<slot>/sleep_<scene>.jpg` 不存在）；下载基址由项目级 OTA 基址 `CONFIG_OTA_URL` 推导 origin（与时钟「今日主题」同源口径）；服务端既有 download 路由（服务端零改动）
  - 输出：① `main/sleep/sleep_theme_download.{h,cc}`（`SleepThemeDownloader`：HTTP 4KB 分块下载 → 临时文件 → 校验（底图**严格 360×360 且 4:4:4 采样**；SFXZ 头合法）→ `rename` 落名 → 翻 NVS `sleep_theme_slot` → 回调热替换重绘）；② `main/sleep/sleep_themes.{h,cc}` 增补纯逻辑判定（origin 推导 / 资源地址拼装 / 备用槽 / JPEG 头解析含 4:4:4 判定）；③ `main/sleep/sleep_app.{h,cc}` 接入（`ShowDial` 呈现失败且资源缺失 → 后台下载；到货 → 翻槽 + 重绘）；④ `main/CMakeLists.txt` 登记新源
  - 不变量：下载**不阻塞**睡眠态进入（期间纯时钟兜底呈现）；下载失败/校验不通过/离线 → **不翻活动槽**、保留旧主题；运行期禁止 `mkdir`（槽目录出厂预置）；littlefs 访问经 `ScopedFileLock` 串行（对齐 T-22 并发安全结论）；下载任务走**片内栈**（PSRAM 栈任务写 littlefs 会 assert，同数字人 `theme_updater` 结论）
  - 验收点：↔ F-1 AC-9（服务端下发、设备运行期下载后动态可用与呈现）/ AC-11（离线纯时钟兜底）/ AC-5（资源损坏退化为静态底图）；host 单测 `test/sleep/test_sleep_theme_download.cc` 6 例（基址推导 / 地址拼装 / 备用槽 / JPEG 尺寸 / 4:4:4 判定 / SFXZ 头）+ QEMU 目标端用例「资源在位 → 背景图真实解码并呈现」（用**服务端真实 4:4:4 资源**作输入，同时验证设备解码器对生产资源的兼容性）
  - 文件范围：允许 `main/sleep/**`、`main/test/test_sleep_dial_qemu.cc`、`main/test/test_dh_render_preview_qemu.cc`、`main/test/sleep_test_jpeg.h`、`main/CMakeLists.txt`、`test/sleep/**`；禁止改 `components/**` 与服务端代码
  - 验证命令：`cmake -S test/sleep -B /tmp/sleep_host && cmake --build /tmp/sleep_host && ctest --test-dir /tmp/sleep_host`（6/6 绿）；`test/boot/run_dh_render_ut.sh`（QEMU UT：新增 T8「背景图真实解码并呈现」PASS；既有 2 例数字人渲染任务用例失败为**既有问题**，与本任务无因果关系，见 report 登记）；`idf.py build`（默认板 exit=0）

## 2026-11-07 缺陷修复轮：主题下载基址改为服务端下发地址（T-27）

触发：运行日志 `sleep: 主题资源下载基址：http://10.0.2.2:8099` + 用户纠偏「主题下载由服务器返回地址，怎么还拼接呢」。根因：T-26 落地时 `SleepApp::Init()` 用 `CONFIG_OTA_URL` 字符串截取拼出下载 origin，而服务端 `handle_play` 经 MCP `self.sleep.start` 下发的 `url`（manifest 直链）本就携带真实可达地址（OTA host/port 与资源服务器未必一致）。

- [x] T-27 主题下载基址改为服务端下发地址（embedded2 · 缺陷修复）
  - 输入：服务端 `self.sleep.start` 入参 `url`（manifest 直链 `http://<真实host:port>/xiaozhi/sleep/download/<scene>/manifest.json`）
  - 输出：① `main/sleep/sleep_app.cc`（`Init` 删除 CONFIG_OTA_URL 拼接 origin；`self.sleep.start` 处理器由服务端 url 推导 origin 注入 `SleepThemeDownloader`，先注入后 `EnterSleep`，下载即用服务端地址）；② `main/sleep/include/sleep_themes.h` + `sleep_theme_download.h` 注释口径同步（`DeriveSleepDownloadOrigin` 输入语义改为通用地址截取）
  - 不变量：下载地址拼装口径不变（`<origin>/xiaozhi/sleep/download/<scene>/sleep_<scene>.<ext>`）；未收到服务端地址前 origin 为空 → 不下载、纯时钟兜底（F-1 AC-11）；失败不翻槽 / 校验口径 / 双槽翻槽等既有语义不变；服务端零改动
  - 验收点：↔ F-1 AC-9（服务端下发、设备运行期下载）；基址推导纯函数行为未变（host 用例零改动沿用）
  - 文件范围：允许 `main/sleep/**`；禁止改 `components/**` 与服务端代码
  - 验证命令：host `ctest --test-dir /tmp/sleep_host` 6/6 PASS（2026-11-07 复跑）；固件构建与真机联网下载全链路未复跑（同 T-26 条件项，待真机验证）

## 20261102_moecat-sleep 睡眠页（移动端界面还原 + sim 链路 · 2026-11-07 并入）

> **并入注记**：本需求原以独立组件 `specs/specs/moecat-sleep/` 推进（SPEC 第 1~2 轮 + tasks 派生），2026-11-07 用户拍板「moecat-sleep 应该合并到 sleep 中去，重复了」，任务清单原样迁入本组件。引用修正：`spec.md` AC 判定句 → F-8（**本节 AC-n 均指 F-8 的 MoeCat-AC-n**）；`data-model.md` §2~§6 → §7；`quickstart.md` §2 S 系 → §7.2 S-M 系、§1 → §7.1；`integration-test.md` IP-1/IT-1 → IP-11/IT-11。**实现已在并入时在途**（`src/moecat/sleep/` 十文件 + `src/assets/images/sleep/` 7 图 + `__tests__/sleep/` 四测试文件已落盘），勾选状态由实现会话按证据回填。

本需求目标：按已交付原型 `Sleep.dc.html` 在 `xiaozhi-esp32-mobile` 还原睡眠 Tab 六区块（头图标题 / 定时六档 / 主题四档+表盘入口 / 白噪音六宫格 / 播放条 / 底部导航由机制层承接），状态收敛 `sleep` 分区、倒计时纯函数单点、`sleep` 事件回填、5 类语义请求 sim 回环；机制层零修改。
本需求独立验证：`npm test -- __tests__/sleep` 全绿 + `npx tsc --noEmit` 0 错 + S-M1~M4 静态扫描命中 0（F-8 MoeCat-AC-1~19 全部机判）即视为本需求完成；`npm run web` 冒烟（quickstart §7.3 P-M1）为手验出口。

- [x] T1 [P] 单测先行骨架：按 AC 派生落位四份测试文件（先跑红）
  - 输入: `specify/spec.md` F-8 AC 判定句 / `data-model.md` §7 / `quickstart.md` §7.2 S-M 系口径；输出: `__tests__/sleep/registrations.test.ts`（AC-1/AC-10 资源行 + AC-17 登记表 + S-M4 owner）、`__tests__/sleep/countdown.test.ts`（AC-15 逐点）、`__tests__/sleep/state.test.ts`（AC-17/AC-18 写入回填 tick）、`__tests__/sleep/static-scan.test.ts`（AC-2/AC-5/AC-19 扫描）；不变量: 测试名一律带 AC 号、断言到值与结构层、不桩被测模块本体；验收点: ↔ AC-1/AC-2/AC-5/AC-10/AC-15/AC-17/AC-18/AC-19（本任务完成时允许红——实现任务 T2~T5 未落地）；文件范围: 允许 `__tests__/sleep/`（新建），禁止 `src/`；验证命令: `npm test -- __tests__/sleep`（预期红）
  - 依赖: 无
- [x] T2 [P] 睡眠图片资源落位（7 张，CHK-6 定稿）
  - 输入: `/home/leiyf/esp/moe-catx-20261019/moecat-app/design/assets/{sleep-hero.jpg,noise-1..6.jpg}`；输出: `src/assets/images/sleep/` 7 张 jpg + `src/images.d.ts`（`declare module '*.jpg'`）；不变量: 不改机制层任何文件、图片只复制不改内容；验收点: ↔ AC-1/AC-10（资源侧前置：文件存在 + tsc 通过）；文件范围: 允许 `src/assets/images/sleep/`、`src/images.d.ts`，禁止其余；验证命令: `npx tsc --noEmit`
  - 依赖: 无
- [x] T3 [P] 倒计时判定纯函数 `countdown.ts`
  - 输入: `data-model.md` §7.1 钳制口径（remain<0 按 0、remain>total 按满值）+ AC-15 公式（具体分钟档进度 = `(1 - remain/total) × 100%`、持续播放恒 100%、剩余文案 `mm:ss`（mm 不补零、ss<10 补零））；输出: `src/moecat/sleep/countdown.ts`——`SLEEP_TIMER_OPTIONS=[15,30,45,60,90,0]`、`computeCountdown(minutes, remain) → { isEndless, clockText, progressPercent }`、`nextTickRemain(remain)` 纯增量函数；不变量: 零 i18n 依赖（前缀拼接归页面）、零色值/文案字面量、无定时器；验收点: ↔ AC-15（逐点：60/3599→≈0.0278%+「59:59」；0 档恒 100%+空串；remain<0→进度 100%；remain>total→进度 0%；NaN→按 0）；文件范围: 允许 `src/moecat/sleep/countdown.ts`，禁止其余；验证命令: `npm test -- __tests__/sleep/countdown.test.ts`（T1 红转绿）
  - 依赖: T1
- [x] T4 [P] sleep 分区登记模块 `state.ts`（INV-3 唯一写入口 + tick 单定时器 + 语义请求单点）
  - 输入: `data-model.md` §7.1（initial `{minutes:60,noise:'rain',theme:'star',playing:false,remain:3600}`、persist `'none'`）、§7.4（`sleep` 事件载荷 `{noise?,playing?,remain?,theme?}` 增量回填）、§7.5（5 类请求形状 `POST /xiaozhi/app/sleep/{timer,noise,theme,play,stop}`）；输出: `src/moecat/sleep/state.ts`——`SLEEP_SLICE_ID/SLEEP_OWNER/SleepSliceState/registerSleepSlice()`、语义写入 `setSleepTimer/setSleepNoise/setSleepTheme/toggleSleepPlaying/stopSleep`、回填 `applySleepEvent(d)`（非法字段忽略不崩溃）、帧搬运 `startSleepFrameCollector(comm)`、tick `startSleepTicker()`（playing && minutes>0 && remain>0 每秒减 1、减至 0 播放态转停止）、请求 `requestSleepTimer/Noise/Theme/Play/Stop`（经统一请求封装 `comm.request`，路径只此一处）；不变量: 分区写入仅本文件（INV-3）、命令名字面量 0（INV-2）、本文件允许 setInterval/store.write（S-M3 豁免）、零色值/文案字面量；验收点: ↔ AC-17/AC-18 + AC-5/AC-8/AC-11/AC-14 请求侧；文件范围: 允许 `src/moecat/sleep/state.ts`，禁止其余；验证命令: `npm test -- __tests__/sleep/state.test.ts`（T1 红转绿）
  - 依赖: T1
- [x] T5 [P] 文案域 `sleep.*` 登记（DEC-3）
  - 输入: `data-model.md` §7.3 键集 + zh 示意值；输出: `src/moecat/sleep/i18n-entries.ts`（`SLEEP_TEXT_KEYS` 零文案字面量）+ `src/moecat/i18n/schema.ts` 追加联合成员 + `src/moecat/i18n/locales/zh.ts`/`en.ts` 全量补齐（`Record` 全量必填编译期兜底）；不变量: 键名点分小写英文、en 值不出现中文、键集与 data-model §7.3 一一对应；验收点: ↔ AC-2/AC-8（文案经键取得 + 页面零文案字面量）；文件范围: 允许 `src/moecat/sleep/i18n-entries.ts`、`src/moecat/i18n/schema.ts`、`src/moecat/i18n/locales/zh.ts`、`src/moecat/i18n/locales/en.ts`，禁止其余；验证命令: `npx tsc --noEmit` + `npm test -- __tests__/sleep`
  - 依赖: T1
- [x] T6 [P] 头图标题区 + 睡眠定时卡组件（UI-C1 / UI-C2）
  - 输入: `mobile-ui.md` §1 区块 1/2、§3 UI-C1/C2、原型实测（头图渐隐 70px、标题 34px、六档 grid gap 6 高 56 radius 14、选中=亮底+主紫描边+外发光）；输出: `src/moecat/sleep/SleepHeader.tsx`（`asset('sleep.hero')` + SVG 渐隐层 + 标题/副标题）+ `src/moecat/sleep/SleepTimerCard.tsx`（六档 `Pressable`，`accessibilityState.selected` 驱动，onPress = 分区写入 + 语义请求）；不变量: 零色值字面量（全令牌）、零文案字面量（`useText`）、零网络原语/定时器（S-M3）、testID `sleep-header/sleep-hero/sleep-title/sleep-timer-card/sleep-timer-opt-{15,30,45,60,90,0}`；验收点: ↔ AC-1/AC-2/AC-3/AC-4/AC-5/AC-6；文件范围: 允许 `src/moecat/sleep/SleepHeader.tsx`、`src/moecat/sleep/SleepTimerCard.tsx`，禁止其余；验证命令: `npx tsc --noEmit`
  - 依赖: T2, T3, T4, T5
- [x] T7 [P] 睡眠主题卡组件（UI-C3）
  - 输入: `mobile-ui.md` §1 区块 3、§3 UI-C3、原型四表盘缩略 SVG（星点/月牙/近黑+时间 23:41/粉紫蓝渐变——按 INV-1 全部以令牌色重绘）；输出: `src/moecat/sleep/SleepThemeCard.tsx`（标题行月亮图标 + 「睡眠主题」+ 「表盘设置」胶囊 → `navigateTo('Watch')` 零请求；四档 SVG 缩略 + 主题名，选中态同口径）；不变量: 零网络（AC-9）、零色值/文案字面量、`'23:41'` 为原型示意静态图形文字非文案键（UI-C3 注记）、testID `sleep-theme-card/sleep-theme-opt-{star,moon,minimal,breath}/sleep-watch-settings`；验收点: ↔ AC-7/AC-8/AC-9；文件范围: 允许 `src/moecat/sleep/SleepThemeCard.tsx`，禁止其余；验证命令: `npx tsc --noEmit`
  - 依赖: T5
- [x] T8 [P] 白噪音卡组件（UI-C4）
  - 输入: `mobile-ui.md` §1 区块 4、§3 UI-C4；输出: `src/moecat/sleep/SleepNoiseCard.tsx`（标题行声波图标 + 六项 grid：封面 `Image`（`asset('sleep.noise.<id>')` 54×40 radius 8）+ 名称，onPress = 分区写入（noise+playing）+ 语义请求）；不变量: 封面缺项走 `asset()` 占位不白屏（AC-10）、零色值/文案字面量、testID `sleep-noise-card/sleep-noise-opt-{rain,wave,forest,fire,cafe,purr}`；验收点: ↔ AC-10/AC-11/AC-12；文件范围: 允许 `src/moecat/sleep/SleepNoiseCard.tsx`，禁止其余；验证命令: `npx tsc --noEmit`
  - 依赖: T2, T4, T5
- [x] T9 [P] 当前播放条组件（UI-C5）
  - 输入: `mobile-ui.md` §1 区块 5、§3 UI-C5、原型播放条（封面 44×44 radius 10 + 名称 14/700 + 剩余 11 + 进度 4px 渐变 + 播放暂停 44 发光圆钮 + 停止 40）；输出: `src/moecat/sleep/SleepNowPlayingBar.tsx`——名称/封面随 `noise`、剩余与进度**只经 `computeCountdown` 单点**（INV-4；`isEndless` 时呈 `sleep.now.endless`）、播放/暂停图标二态 + 停止钮；不变量: 呈现值不复制算式（AC-15）、点击只写分区 + 请求（AC-14）、零色值/文案字面量、testID `sleep-now-playing-bar/sleep-now-cover/sleep-now-name/sleep-now-remain/sleep-now-progress/sleep-toggle-play/sleep-stop`；验收点: ↔ AC-13/AC-14/AC-15/AC-16；文件范围: 允许 `src/moecat/sleep/SleepNowPlayingBar.tsx`，禁止其余；验证命令: `npx tsc --noEmit`
  - 依赖: T3, T4, T5
- [x] T10 屏装配 + 域登记入口 + 注册表 Sleep 行替换（注册点①②）
  - 输入: `design.md` 并入节控制流 / `mobile-ui.md` §2 落点树；输出: `src/moecat/sleep/SleepScreen.tsx`（六区块布局 + 安全区 + `useEffect` 挂载启动/卸载停止 tick——页面零定时器、容忍分区读）+ `src/moecat/sleep/index.ts`（装配 `assembleSleep()`：registerSlice + registerEvent('sleep') + registerAsset ×7 ESM + 回填搬运挂接，幂等、模块加载执行一次并导出供测试复位后重装）+ `src/moecat/nav/registry.ts` `Sleep` 行 `component: PlaceholderMain → SleepScreen`；不变量: 机制层除注册表行替换外零修改（SC-3 ≤4 登记点）、注册表其余 21 行不动；验收点: ↔ AC-1/AC-3/AC-7/AC-10/AC-12/AC-13/SC-3 + AC-9（导航可达）；文件范围: 允许 `src/moecat/sleep/SleepScreen.tsx`、`src/moecat/sleep/index.ts`、`src/moecat/nav/registry.ts`，禁止其余；验证命令: `npx tsc --noEmit` + `npm test`
  - 依赖: T2~T9
- [x] T11 集成测试 IT-11 `MoeCatSleepScreenIT`（IP-11 全链路，六组断言，虚拟时钟）
  - 输入: `integration-test.md` IT-11 六组断言 + `__tests__/helpers/it-utils.tsx` 装配同构工具；输出: `__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx`——①六区块渲染+初始态（AC-1/3/7/10/12/13）②交互+网络桩恰一次+播放条联动（AC-4/5/6/8/11/14/16）③虚拟时钟 tick（`jest.useFakeTimers({doNotFake:['setTimeout']})`，AC-18）④回填增量（AC-17）⑤导航零请求+返回保持（AC-9）⑥静态扫描互证（AC-19）；不变量: 真渲染 MoeCatApp 全链、帧经 sim push 句柄注入、不 store.write 直喂中间态；验收点: ↔ IP-11 / IT-11（测试类回填 `integration-test.md`）；文件范围: 允许 `__tests__/sleep/it/`、`specify/integration-test.md`（仅回填测试类列），禁止其余；验证命令: `npm test -- __tests__/sleep/it`
  - 依赖: T10
- [x] T12 验证总闸（L1 全量 + L2 + S-M 系机判）
  - 输入: `quickstart.md` §7.1/§7.2；输出: 全绿证据（L1 `npm test` 既有用例 0 新增失败 + `__tests__/sleep` 全绿；L2 `npx tsc --noEmit` 0 错、`npm run lint` 0 新增告警；S-M1~M4 扫描命中 0）；不变量: 失败走有界修复循环（≤5 次）不删测试不放宽断言；验收点: ↔ SC-2（AC-1~AC-19 全机判）+ SC-3（S-M4 登记点核对）；文件范围: 只读验证 + 允许按失败修 `src/moecat/sleep/`、`__tests__/sleep/`；验证命令: `npm test && npx tsc --noEmit && npm run lint` + S-M 系 grep
  - 依赖: T11

可并行组：{T1}→{T2, T3, T4, T5}→{T6, T7, T8, T9}→T10→T11→T12（组内文件范围互不交叉，满足并行三前提；本会话单代理按序执行、组内文件互不触碰）。
依赖顺序：T1 → T2~T5 → T6~T9 → T10 → T11 → T12。

**完工证据（20261102_moecat-sleep · 2026-11-07 实现会话回填）**

- L1 单测：`npm test` 全量 46 套件 / 275 用例全绿（基线 242 + 本需求新增 33，既有用例 0 新增失败）；`__tests__/sleep` 32 用例（registrations 5 / countdown 8 / state 8 / static-scan 5，含变异判红自检）+ `__tests__/sleep/it/MoeCatSleepScreenIT.test.tsx` 6 用例（IT-11 六组）。
- L2 静态：`npx tsc --noEmit` 0 错；`npm run lint` 仓库总数 332→326（修复 void×5 + 未用导入×1，`src/moecat/sleep/` 与 `__tests__/sleep/` 定向 lint 0 新增）。
- S-M 系（quickstart §7.2）：S-M1 色值 0 / S-M2 文案 0 / S-M3 页面禁用原语 0 / S-M4 登记点各恰 1 处（注册表 Sleep 行=SleepScreen、`sleep` 分区、`sleep` 事件、7 资源、`sleep.*` 键集，owner=20261102_moecat-sleep）。
- AC 覆盖：MoeCat-AC-1~19 全部有带 AC 号测试方法（29 个，`grep AC-n` 可定位），缺口 0；IT-11 测试类已回填 `integration-test.md` IP-11。
- 机制层零修改核对：改动仅 `src/moecat/sleep/`×10 文件、`src/assets/images/sleep/`×7、`src/images.d.ts`、`src/moecat/i18n/schema.ts`（键联合追加）、`src/moecat/i18n/locales/{zh,en}.ts`（键值追加）、`src/moecat/nav/registry.ts`（Sleep 行组件替换，注册点①）。
- 手验项：P-M1 Web 冒烟（`npm run web` 目视对照原型）与 iOS 真机为环境条件项（WSL），归 ⑤ UAT，未在本会话执行。

## 20261107 验收纠偏回流批（睡眠屏幕主题自建 · 按 A）

> 用户原文与拍板见 `specs/changes/20261102_moecat-sleep/requirement.md`。顺序铁律：先 SPEC 文档回流（T-S1）→ 机制层同步（T-S2）→ 实现（T-S3）→ 补测与验证（T-S4）；端点 / 分区契约零变更。

- [x] T-S1 SPEC 五件套与需求台账回流（先文档后实现）
  - 输入: 用户 2026-11-07 验收纠偏原文 + 拍板「按 A」、原型 `Sleep.dc.html`、`watchface` 两层渲染语义、已冻结五件套
  - 输出: `spec.md` F-8 能力③ / AC-9 / 边界 / 范围 / P-5 / 变更记录（回流段）；`mobile-ui.md` §1 区块4 / §2 落点树 / §3 UI-C3 / §6；`data-model.md` §7.3 文案键；`integration-test.md` IP-11 断言⑤；`checklists.md` 口径修订留痕；`requirement.md` 留档；`loop-state.json` 刷新
  - 不变量: F / INV 实质 / SC / 端点 / `sleep` 分区契约零变更；仅按 SC-1 扩展点追加归属本组件的新屏行
  - 验收点: ↔ AC-9
  - 文件范围: 允许 `specs/specs/sleep/**`、`specs/changes/20261102_moecat-sleep/requirement.md`；禁止改 `src/`、禁止新建需求 ID / 组件
  - 验证命令: `git -C /home/leiyf/esp/xiaozhi-esp32-event diff --stat -- specs/specs/sleep specs/changes/20261102_moecat-sleep`
  - 依赖: 无
- [x] T-S2 机制层同步（屏数口径 22/23 → 26 + 追加 `SleepTheme` 行）
  - 输入: `moecat-app` 三份契约文档当前「22 项」滞后口径、代码 `registry.ts` 实际 25 项（含历史扩表 `ExprPacks`/`DeviceRegister`/`DeviceDetail`）
  - 输出: `spec.md` 屏拓扑计数（12/50/124/343）、`data-model.md` §7（标题 / `MoeCatScreenId` 联合 / 保留项数 / 追加 `SleepTheme` 行）、`xiaozhi-esp32-mobile-api.md`（API-4 联合类型 + `MOECAT_SCREENS` 长度）统一为 26 项，注明完整集合以 `registry.ts` 为准
  - 不变量: 机制层复用机制 / 通信层 / 令牌表 / 既有屏定义零修改；仅补计数与追加归属本组件的行（SC-1 扩展点）
  - 验收点: ↔ INV-6 / SC-1
  - 文件范围: 允许 `specs/specs/moecat-app/**`；禁止改 `src/`
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event && git diff --stat -- specs/specs/moecat-app`
  - 依赖: T-S1
- [x] T-S3 注册表加 `SleepTheme` 行 + 新增 `SleepThemeSettingsScreen` + 改胶囊/回调/文案键
  - 输入: UI-C3（回流后）、`registry.ts` 现状、`SleepThemeCard.tsx` / `SleepScreen.tsx`、`i18n-entries.ts` 键集
  - 输出: `registry.ts` 追加 `SleepTheme` 行（owner=本需求）+ `MoeCatScreenId` 联合加 `'SleepTheme'`；新增 `src/moecat/sleep/SleepThemeSettingsScreen.tsx`（标题 + 大预览 + 四档选择，复用 `sleep` 分区与 `set_sleep_theme` 请求 + 返回）；`SleepThemeCard.tsx` 胶囊回调 `onWatchSettings → onScreenTheme`（`navigateTo('SleepTheme')`）；`SleepScreen.tsx` 同步回调名；文案键 `sleep.theme.watchSettings → sleep.theme.screenTheme`，新增 `sleep.theme.screenTitle` / `sleep.theme.screenHint`（`i18n-entries.ts` + zh/en）
  - 不变量: 页面零直写分区、上行只经 `comm.request`、`set_sleep_theme` 语义不变、删除一切 `Watch` 引用、静态扫描（零色值 / 零文案字面量）口径不变
  - 验收点: ↔ AC-7, AC-8, AC-9
  - 文件范围: 允许 `src/moecat/sleep/**`、`src/moecat/nav/registry.ts`、`src/moecat/i18n/**`；禁止改 `events.ts` / `state.ts` / `comm/` / 其它域 / `Watch` 屏
  - 验证命令: `npx jest __tests__/sleep && npx tsc --noEmit`
  - 依赖: T-S1, T-S2
- [x] T-S4 改 IT-11⑤ 断言 + 定向验证
  - 输入: TC 回流 IP-11 断言⑤（`Watch → SleepTheme` 自有屏）、`MoeCatSleepScreenIT.test.tsx` 现有断言⑤、文案键改名
  - 输出: IT 断言⑤ 由「`Watch` 屏」改为「`SleepTheme` 屏（sleep 自有屏，非 `Watch`）+ 网络桩 0 + 返回选中态保持」；跑定向 jest / tsc / lint 并回填证据、勾选回流批任务、刷新 `loop-state.json`
  - 不变量: 不删题不降断言；AC 派生单测名带 AC 号
  - 验收点: ↔ AC-9 + IP-11
  - 文件范围: 允许 `__tests__/sleep/**`、`specs/specs/sleep/loop-state.json`；禁止改生产代码（如需改先重开任务）
  - 验证命令: `cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-mobile && npx jest __tests__/sleep && npx tsc --noEmit && npx eslint src/moecat/sleep src/moecat/nav/registry.ts`
  - 依赖: T-S3

可并行组：{T-S2, T-S3} 文件不交叉可按「机制层同步先落、实现后用」顺序执行；T-S4 依赖两者。
依赖顺序：T-S1 → T-S2 → T-S3 → T-S4

### 回流批完工证据（2026-11-07，机器判定）

- 门禁：`npx jest __tests__/sleep __tests__/moecat/nav __tests__/it/MoeCatNavIT __tests__/it/MoeCatSleepScreenIT` 全绿；`npm test` 全量 **58 套件 passed / 358 passed / 7 skipped / 0 failed**；`npx tsc --noEmit` **0 错**；定向 `npx eslint src/moecat/sleep src/moecat/nav/registry.ts` **0 problems**。
- 顺序留痕：SPEC 五件套与台账先落盘 → 机制层三份同步（屏数 22/23→26 + 追加 `SleepTheme` 行）→ 实现（registry 加行 + 新增 `SleepThemeSettingsScreen` + 胶囊/回调/文案键）→ 补测与验证（IT-11⑤ 断言改写、机制层导航测试屏数同步）；`loop-state.json` 刷新为回流批 verified。
- 验收结论归 ⑤ 人工终验（SleepTheme 屏视觉 / 返回保持需在 Web / 真机目视确认）。

## 20261112_sleep-switch-effective 睡眠切换即生效与名实一致修复

本需求目标：设备端受理即呈现与持久化、服务端起播场景来源收口（pack≡scene）、移动端主题四档映射真实场景、IT 请求形状对齐真实移动端——修复「切主题/白噪不生效、跳回纯时钟」全链
本需求独立验证：IT-13（真实形状 + 断言⑦⑧）server 侧全绿 + server/mobile 定向单测全绿 + 设备端 host ctest 与 idf.py build 通过即视为完成（设备侧真实呈现归 IT-12 条件项）
- [ ] T-28 [P] server 单测先行：起播场景来源与 pack≡scene 四分支用例（真实形状 `{playing}` 起播取最近选择场景 / 无选择回落 rain / 显式 noise 优先 / 播放中切主题后停止再起播跟随；断言 manifest url 与 theme_pack_url 同场景 id）——先跑失败
  - 输入: server-api.md §1.10 优先级口径；输出: `xiaozhi-esp32-server/tests/test_sleep_playback_controls.py` 新增 4 用例（名带 `20261112` 与语义描述）；不变量: 既有 AC-23~27 用例不改口径、显式 noise 分支兼容保留；验收点: ↔ F-9/AC-13；文件范围: 允许 `xiaozhi-esp32-server/tests/test_sleep_playback_controls.py`；验证命令: `python -m pytest tests/test_sleep_playback_controls.py -k 20261112`（先红）
  - 依赖: 无
- [ ] T-29 [P] mobile 单测先行：主题四档映射请求体用例（star/moon/minimal→rain、breath→fireplace；主屏与设置屏同口径）——先跑失败
  - 输入: mobile-ui.md §6.4 映射表；输出: `xiaozhi-esp32-mobile/__tests__/sleep/` 新增映射用例；不变量: 选中态仍写本地四档 id、回填守卫行为不变；验收点: ↔ F-8/AC-28；文件范围: 允许 `xiaozhi-esp32-mobile/__tests__/sleep/`；验证命令: `npx jest __tests__/sleep`（先红）
  - 依赖: 无
- [ ] T-30 server `handle_app_play` 起播场景来源收口：显式 noise → `_SELECTED_THEME[key]` → `"rain"`，`_start_scene` 的 `theme_pack_url` 恒取起播场景 id（pack≡scene）；令 T-28 转绿
  - 输入: T-28 红用例；输出: `core/api/sleep_app_handler.py` 起播分支修改；不变量: 暂停/恢复/幂等播放中分支与 AC-23~27 语义零变更、设备 `self.sleep.*` 协议零变更；验收点: ↔ F-9/AC-13；文件范围: 允许 `xiaozhi-esp32-server/core/api/sleep_app_handler.py`；验证命令: `python -m pytest tests/test_sleep_playback_controls.py tests/test_sleep_app_api.py`（全绿）
  - 依赖: T-28
- [ ] T-31 mobile 主题四档映射实现：`state.ts` 增暂定映射表（与 `toRealSceneId` 同址单点）、`requestSleepTheme` 发映射后场景 id；令 T-29 转绿
  - 输入: T-29 红用例；输出: `src/moecat/sleep/state.ts` 映射表与请求体修改；不变量: 分区形状、回填守卫、`SleepThemeSettingsScreen` 同口径、零 UI 结构变更；验收点: ↔ F-8/AC-28；文件范围: 允许 `xiaozhi-esp32-mobile/src/moecat/sleep/state.ts`、`SleepThemeSettingsScreen.tsx`（如需同口径）；验证命令: `npx jest __tests__/sleep && npx tsc --noEmit && npx eslint src/moecat/sleep`
  - 依赖: T-29
- [ ] T-32 IT-13 / IT-12 请求形状订正与断言⑦⑧落地：起播调用改 `{playing}` 真实形状、显式 noise 单列用例；实跑回填 `integration-test.md`
  - 输入: T-30 实现后行为；输出: `tests/test_sleep_playback_controls_it.py`、`tests/it/test_sleep_real_three_end.py` 形状订正 + 实跑证据回填；不变量: 断言①~⑥语义不弱化、IT-12 三端真实性约束不放松；验收点: ↔ IP-13/IT-13⑦⑧、IP-12⑨；文件范围: 允许两 IT 文件与 `integration-test.md` 回填行；验证命令: `python -m pytest tests/test_sleep_playback_controls_it.py`（IT-12 按 quickstart §8.3 条件执行）
  - 依赖: T-30
- [ ] T-33 设备端回归与文档收口：embedded2 host ctest（sleep 套件）+ moe 板 `idf.py build`（覆盖在途 sleep_app/sleep_theme_download 改动）+ tasks 勾选、loop-state 刷新、review 证据快照
  - 输入: 在途设备端修复（受理即 ShowDial/SaveConfig、busy 如实回调）；输出: host/build 通过证据 + 文档状态收口；不变量: 设备端本轮零新增代码改动（仅验证）；验收点: ↔ 本需求独立验证出口；文件范围: 允许 `specs/specs/sleep/`（loop-state/review/tasks）；验证命令: host ctest + `idf.py build`
  - 依赖: T-30, T-31, T-32

可并行组：{T-28, T-29}；依赖顺序：T-28 → T-30 → T-32 → T-33；T-29 → T-31 → T-33
## 20261202_sleep-six-scenes 睡眠主题/白噪音档位开放六档（PAOPAO SleepOS 音源提取入库）

本需求目标：撤销 `20261117_sleep-converge-real` 两档收敛、恢复六档真实场景 id 并补齐四档音源缺口（PAOPAO SNZ1 提取），服务端代码/固件/DDL 零改动
本需求独立验证：睡眠域 jest（除 master 既存失败 MoeCatSleepScreenIT 注册表 28→29）全绿 + 服务端 `_load_index/_resolve_music` 冒烟六档全 OK + tsc 无 sleep 域新错误即视为完成
- [x] T-34 SPEC 回流：spec.md（F-8 概述/③④区块/AC-7~12/AC-20/F-9/AC-11/变更记录）、data-model.md（§7.2/§7.3/DM-CHA-05）、integration-test.md（IT-11 断言口径注记）、mobile-ui.md（§1/§3/宽度注记/现口径/UI-CHA-13）
  - 输入: 用户拍板方案 A；输出: 四份设计文档两档→六档；验收点: ↔ F-8/AC-7/AC-10/F-9/AC-11；文件范围: `specs/specs/sleep/specify/`；验证: 逐条替换 miss=NONE
- [x] T-35 服务端数据：`index.json` 登记 6 场景；cafe/forest/ocean/purr 补 `manifest.json`（music 指向 `<scene>.mp3`）+ mp3（PAOPAO `.spk` SNZ1 → Ogg Opus → ffmpeg `-ar 24000 -ac 1 -b:a 48k`）
  - 输入: PAOPAO scene_packs/*.spk；输出: `data/sleep/` 9 个文件；不变量: 服务端代码零改动、rain/fireplace 音源不动；验收点: ↔ F-9/AC-11；验证: `_load_index`/`_resolve_music` 冒烟
- [x] T-36 移动端档位开放：`state.ts` 三组集两档→六档（`SLEEP_NOISE_IDS`/`SLEEP_REAL_SCENE_IDS`/`SLEEP_THEME_IDS`）；`index.ts` 登记 4 封面（PAOPAO 底图 240×240）；`SleepThemeCard` 新增 CafeDial/ForestDial/OceanDial/PurrDial 四枚缩略 SVG（色值全 token）；i18n-entries + locales zh/en 各 +8 键
  - 输入: T-34 契约；输出: 5 个源文件 + 4 张封面；不变量: 初始 rain、回填同名不跳回、宽度 84px 固定单行口径、分区形状不变；验收点: ↔ F-8/AC-7/AC-10/AC-20/AC-28；验证: `pnpm exec tsc --noEmit` 无 sleep 域新错
- [x] T-37 测试随 AC 更新：`state.test.ts` AC-28/AC-11 合法集断言两档→六档、`MoeCatSleepRealChannelIT` AC-11 同步；睡眠域 `pnpm exec jest __tests__/sleep` 46/47 过（唯一失败 = master 既存 `MoeCatSleepScreenIT` 注册表 28→29，非本轮引入，已在 changes.md 如实登记）
  - 输入: T-36 六档口径；输出: 2 个测试文件；验收点: ↔ AC-28/AC-11；验证命令: `pnpm exec jest __tests__/sleep`
## 20261202_sleep-ui-merge-scene 睡眠页主题卡与白噪音卡合并为场景卡

本需求目标：删独立主题卡（噪音+主题单维度），点白噪音恰一次 /noise 请求、主题下发走服务端既有链路（pack≡scene）；服务端/设备端零改动
本需求独立验证：睡眠域 jest 46/47 过（唯一失败 = master 既存 MoeCatSleepScreenIT 注册表 28→29）+ 全量失败集与 master 基线一致零新增 + tsc 无 sleep 域新错误即视为完成
- [x] T-38 SPEC 回流：spec.md（③④ 区块合并、AC-7/8/9/20 改写、F-CHA-11 变更记录）、mobile-ui.md（§1 第 4 行删除/第 5 行改场景卡/UI-C3 删/UI-CHA-14）、data-model.md（§7.2 /theme 标注 UI 不再调用/DM-CHA-06）、integration-test.md（IT-11 合并断言注记）
  - 输入: 用户确认推荐方案；输出: 四份设计文档；验证: 逐条替换 miss=NONE
- [x] T-39 实现：删 `SleepThemeCard.tsx`；`SleepScreen.tsx` 删 import/onPickTheme/渲染行；`state.ts` `setSleepNoise`/`selectSleepNoise` 同写 noise+theme 双字段；i18n zh/en/i18n-entries 删 `sleep.theme.*` 7 键
  - 输入: T-38 契约；输出: 6 个源文件 + 1 删除；不变量: 分区形状不变、初始 rain、/theme 端点兼容保留（requestSleepTheme/setSleepTheme 无 UI 调用）；验收点: ↔ F-8/AC-7/AC-8/AC-28；验证: `pnpm exec tsc --noEmit` 无 sleep 域新错
- [x] T-40 测试改写：`chip-layout.test.tsx` 删主题卡组（AC-20/21 单卡口径）；`state.test.ts` AC-8 改写为「点噪音同写双字段」（AC-11）；`MoeCatSleepScreenIT` IT-11① 删主题断言 + 补六档场景断言 + 主题卡残留命中 0、IT-11② 删 /theme 点击、IT-11④ 删主题保持；全量失败集与 master 基线完全一致零新增
  - 输入: T-39 实现；输出: 3 个测试文件；验收点: ↔ AC-7/AC-8/AC-9/AC-11/AC-20；验证命令: `pnpm exec jest __tests__/sleep`（46/47，唯一失败 master 既存）
## 20261202_sleep-dial-top-band 睡眠表盘时间带底部→顶部留白区

本需求目标：PAOPAO 六场景底图底部为猫/桌面主体、顶部为暗色留白，时间文字带自底部 y292~340 上移至顶部 y10~58（六场景统一），渲染机制不变（底图恢复 + 白字 alpha 叠画）
本需求独立验证：ESP-IDF v6.0.2 `idf.py build` 全量编译 + 分区表校验通过（exit 0）即视为完成；真机目视归 ⑤ 用户验收
- [x] T-41 实现：`main/sleep/sleep_dial.cc` `kClockBandY0/Y1` 292/340→10/58 + 注释更新
- [x] T-42 SPEC 回流：spec.md F-1 能力表时间文字行 + F-CHA-12 变更记录；embedded2-api.md §2.7 文字带取值 [10,58]
- [x] T-43 构建验证：sdkconfig 被 set-target 污染后已恢复（git checkout），按既有配置重建 exit=0；无既有测试断言时间带位置（grep test/ 零命中），真机目视归 ⑤
