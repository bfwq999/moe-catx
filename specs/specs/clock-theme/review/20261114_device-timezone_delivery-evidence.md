# 交付证据快照：20261114_device-timezone（任务→AC→证据）

> 阶段 C 归档留证（tasks 分节与 loop-state 删除前的任务→AC→证据映射；过程数据不留痕，本快照为唯一交付侧留痕，需求台账在 `specs/changes/20261114_device-timezone/`）。需求分支 `xiaozhi-esp32-device-timezone`，冻结批 `20261114_tz-b1`。合入主干时集成产物改号 IP-9→IP-10、IT-15→IT-16（master 侧 20261113_watch-prototype-align 已占用 clock-theme 组件内 IP-9/IT-15）。

## 一、任务→AC→证据映射

| 任务 | AC | 组件/子工程 | 证据（文件:断言） |
| --- | --- | --- | --- |
| T13 tz.*/me.timezone 键与译文登记（+DM-CHA-02 补 tz.saveOk/tz.saveFail） | AC-13/AC-14 文案前提 | moecat-me/mobile | `src/moecat/me/i18n-entries.ts` 17 键、`i18n/locales/zh.ts`/`en.ts` 译文；`__tests__/me/static-scan.test.ts` AC-9 零字面量 PASS |
| T14 timezone 分区 + saveTimezone 单点 | AC-14 | moecat-me/mobile | `src/moecat/me/timezone.ts`（persist 'async' 写穿/水合 + comm.request 单点）；static-scan INV-1 破例单点收窄放行 PASS |
| T15 Timezone 屏 + 导航 + 入口行 | AC-13/AC-14 | moecat-me/mobile | `TimezoneScreen.tsx`（12 预设/环点/pill 保存/状态提示行）+ `registry.ts` Timezone 行 + `MeScreen.tsx` 分组行；AC-2 行数 6→7（F-CHA-01 回流） |
| T16 单测 + IT-5 | AC-13/AC-14、IP-8/IT-5 | moecat-me/mobile | `__tests__/me/TimezoneScreen.test.tsx` 5 用例（含真装配 IT-5 全链）+ `MeScreen.test.tsx` 增行驱动；`pnpm test` 659 passed 0 failed |
| T51 迁移 + ORM + 快照 | AC-32 数据前提 | clock-theme/server | `V20261114112947__add_devices_timezone_offset.sql` + `models.py` + `schema.sql` 三处同步；迁移实跑验证：列 NOT NULL DEFAULT 480 + CHECK 越界拦截 OK |
| T52 MCP 函数工具 | AC-32 | clock-theme/server | `set_device_timezone.py`（build_set_timezone_frame/is_valid_timezone_offset 纯函数 + 装饰器注册）；帧形状值层断言 PASS |
| T53 TimezoneHandler + 路由 | AC-32 | clock-theme/server | `timezone_handler.py` + `http_server.py` POST/OPTIONS `/xiaozhi/timezone`；UNAUTHORIZED 401 / NO_DEVICE / NO_DEFAULT_DEVICE / BAD_REQUEST 越界零落库零下发 全 PASS |
| T54 设备上线补发 | AC-32 | clock-theme/server | `sync_device_timezone_on_ready` + `mcp_handler.py` 就绪钩子（惰性导入、失败不阻断）；补发恰 1 帧 + 缺省 480 用例 PASS |
| T55 pytest AC-32 + IT-16②段 | AC-32、IP-10/IT-16② | clock-theme/server | `tests/test_timezone_handler.py` 11 用例全绿（落库值/恰 1 转发帧值断言/越界/无设备/401/离线落库/上线补发）；全量回归 586 passed |
| T56 clock_timezone.h + host 单测 | AC-30/AC-33 纯逻辑段 | clock-theme/embedded2 | `clock_timezone.h`（动作判定/范围校验/TZ 串构造取反语义/帧提取）；`test_clock_timezone.cc` 11 用例全绿（ac30_/ac33_ 带号可 grep） |
| T57 .cc + 启动接入 + 下行分流 | AC-30/AC-31/AC-33 行为段 | clock-theme/embedded2 | `clock_timezone.cc`（setenv/tzset + NVS 写）+ `clock_app.cc` 启动 LoadFromNvs + `xiaozhi_app.cc` 先于 url 门分流；`idf.py build` qemu 板 EXIT=0 |
| T58 QEMU IT-16③段 | AC-30/AC-31/AC-33、IP-10/IT-16③ | clock-theme/embedded2 | `test_timezone_it_qemu.cc` 5 用例 + `run_timezone_it15.sh`（端口 5591）；实跑 PASS：ac30_apply_positive480 / ac30_apply_negative300 / ac33_out_of_range_ignored / ac31_load_from_nvs_restart / ac30_clock_face_rerender_diff；同二进制 36 Tests 0 Failures；L2 启动链路 PASS |

## 二、六步取证核验（阶段 C）

1. **集成点矩阵缺口**：moecat-me IP-8 → IT-5、clock-theme IP-10 → IT-16，矩阵缺口 0（两份 integration-test.md 已回填测试类，TC-CHA-04 置 done）。
2. **IT 测试类定位**：IT-5 = `__tests__/me/TimezoneScreen.test.tsx`（真装配段）；IT-16 = `tests/test_timezone_handler.py`（②段）+ `main/test/test_timezone_it_qemu.cc`（③段）——全部实跑定位，无 `@Disabled`/空方法体。
3. **断言未降标准**：值层断言齐备——请求体 `timezone_offset` 具体值、分区回写值、落库值==入参、转发帧 action+offset、`getenv("TZ")` 精确串、固定 epoch `localtime_r` 偏移秒数、NVS 读回值、时间窗像素差异计数。
4. **装配同构**：IT-5 真渲染 MoeCatApp 全链（Store→LaunchGate→Comm(sim)→Navigator→外壳+屏，不桩屏）；IT-16③ 真实 NVS/littlefs/newlib TZ/渲染循环（BUILD_TESTS 与交付同源构建，sim 只替换服务端网络层同 IT-9 口径）。
5. **单测断言深度**：结构化产物类 AC（帧 payload、落库行、分区值、TZ 串）全部断到值与结构层；变异判红自检——offset 值变异/分区值变异/TZ 串变异均会转红（tz05~tz08 精确串断言、tz07 边界例、ac32 落库值逐例断言）。
6. **AC 号对账**：AC-13/AC-14 → mobile 测试名命中 11 处；AC-32 → server `test_ac32_*` 命中 21 处；AC-30/AC-31/AC-33 → embedded2 `ac30_/ac31_/ac33_` 测试名命中 11 处 + IT-16 五用例带号；本期不做标注：AC 集合无「本期不做」条目（夏令时/IANA/12 小时制属范围外，spec.md 非目标已声明）。

## 三、缺口四分类与统计

- 核对覆盖：AC 全集 6 条（AC-13/14/30/31/32/33）+ 集成点 2 个 + IT 2 条 + 设计要求（embedded2-api §1.13 处理逻辑 5 步、xiaozhi-server-api §1.5 路由语义、data-model §5.3.4、取舍 7）+ 三工程 AGENTS.md 基线条款（端口纪律/worktree 隔离/迁移三处同步/测试目录约定/层依赖方向）。
- **missing: 0｜partial: 0｜contradicts: 0｜unrequested: 1**（P3，登记待 ④ 判定）：`MoeCatHeaderIT.test.tsx` mountOn 挂载竞态收敛（navRef 未就绪吞导航的有界重发）——本需求 registry 增行触发其复现窗口的既有竞态，修复属测试基建稳定性改动，超出本需求 spec 范围，保留理由：不修则既有 IT 在负载下持续抖动（基线可复现）。
- 三端契约对账：动作名 `self.device.set_timezone`（server/device 双侧）、路由 `/xiaozhi/timezone`（server 注册/mobile 常量）、字段 `timezone_offset`（6 文件贯穿三端）——一致，无孤儿。

## 四、既存失败留证（非本需求引入）

- server：`test_db_migration.py` 2 红（断言冻结于单迁移期，20261028 起即红；移除本迁移实测同样 2 红）；`test_clock_package_import.py` 收集错误（跨仓 scripts 分支缺 `build_clock_theme.py`）。
- embedded2 host：`clock_pack_roundtrip`（同根因 scripts 缺包）、`digital_human/test_rig_pack`（dh 夹具陈旧：包内 JSON 段 189424 vs 主题源 200265，生成器在跨仓 scripts）。
- mobile：`tsc` 基线 28 条既存错误（moecat-device 域 `DeviceRecord.status` 测试夹具缺字段），本需求零新增。
