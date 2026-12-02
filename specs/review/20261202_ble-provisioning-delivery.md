# 交付证据快照：20261202_ble-provisioning 蓝牙配网能力

- 交付日期：2026-12-02
- 需求分支：`xiaozhi-esp32-moecat-pairing`（worktree `/home/leiyf/esp/xiaozhi-esp32-moecat-pairing`）
- 提交链：`36315430` T1/T2 → `46cb497e` T3–T11 → `c1042c98` 阶段 C 补 AC-15/16

## 任务 → AC → 证据

| 任务 | AC | 证据 |
|---|---|---|
| T1 依赖+文案键 | AC-1 | `src/moecat/pairing/i18n-entries.ts` 39 键 × zh/en 39 译文，tsc 全量必填通过 |
| T2 运行时类型 | AC-4/5/11 | `src/moecat/pairing/types.ts`，tsc 零 pair 错误 |
| T3 API 单测 | AC-4/5/6/8/10/13 | `__tests__/moecat/pairing-api.test.ts` 6 用例带号 |
| T4 四屏单测 | AC-1/2/3/7/9/11/12/14 | `__tests__/moecat/pairing-screens.test.tsx` 11 用例带号 |
| T5 集成测试 | IP-1~IP-4 | `__tests__/it/PairProvisionIT.test.tsx` 4 IT + 7 it 全绿 |
| T6 BluFi 帧 | AC-4/5/6/8 | `ble/blufi.ts` 标准帧 + AES-CTR 密文，`bleConnected → wifiOk` 判据 |
| T7 扫描会话 | AC-2/9/10/12/13 | `ble/scanner.ts`（Xiaozhi-Blufi 过滤 / Moe-Cat X 显示）、`ble/session.ts` 连接轮换 |
| T8 API 签名 | AC-3/4/6/10/11/13/16 | `api.ts` 五签名 + close + receiveStage，错误映射 FailureReason |
| T9 四屏 | AC-1/2/3/5/7/8/9/11/12/14 | `Pair{1,2,3,4}Screen.tsx` 零色值/零文案字面量 |
| T10 导航接线 | AC-1/14 | `registry.ts` 四屏 component + owner 改为 `20261202_ble-provisioning` |
| T11 全量验证 | 全部 | `pnpm test` 本次 22/22；全量 733 passed，4 套件基线失败（stash 对比确认） |
| T12 阶段 C 补测 | AC-15/16 | `PairProvisionIT.test.tsx` 两条带号静态断言 |

## 三方一致性核对（阶段 C）

- 屏注册：4 屏 component 非 null、owner 全指向本需求 ✅
- 文案键：`PAIR_TEXT_KEYS` / zh.ts / en.ts 各 39 键，一一对应 ✅
- 「记住网络」：无功能残留（仅变更记录说明）✅
- 凭据零明文：无 console/日志打印密码；帧为 AES-CTR 密文 ✅
- tsc：pair 相关 error 0（21 个既有基线 error 与本需求无关）✅
- lint：pair 相关 error 0（其余为基线）✅

## 缺口与处置

- AC-15/AC-16 初检 `missing/P2` → T12 补带号测试转绿（机器循环，已回阶段 B 完成）。
- `MoeCatChannelIT` AC-34 零设备直连机判因配网例外告警 → 更新机判为「pairing 域 + pair.* 文案例外，其余恒守」，与 SPEC INV-2 一致。
- 4 个测试套件（header-shell / OfflineForm / SleepScreenIT / AiScreenIT）失败经 `git stash` 基线对比确认为既有失败，非本需求引入。
- 真机 BLE ↔ 固件 BluFi 握手实跑列为「本期不做」（integration-test.md 已写明升级条件），无真机环境时不判 FAIL。

## 交付闸门

- AC-1~AC-16 全覆盖（grep 带号测试）✅
- IP-1~IP-4 集成点缺口 0、IT 测试类落地 ✅
- 本次测试 22/22 + 7/7 全绿 ✅
- 三方一致性 + 零类型/lint 错误 ✅

## 合并状态（例外，待人工裁决）

- 需求分支从旧 `master`（含历史大文件）分出；当前工作区主干为重建的 `clean-master`（清除 47 万行大文件 / node_modules，跟踪 origin/master），两分支**历史不相关**，`git merge --no-ff` 报 `refusing to merge unrelated histories`。
- 已按例外处置：代码与交付状态在需求分支落盘、worktree 保留、未强推、未静默跳过合并；请人工裁决合并方式（如 `--allow-unrelated-histories` 合并 / cherry-pick 三个提交 / 以 clean-master 为准另建分支）。
