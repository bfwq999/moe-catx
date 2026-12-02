# quickstart.md — log-timestamp 公共·可运行端到端验证

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./quickstart.md` 平移；历史看 git。）

> 各 AC/TP 的执行命令与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；构建/运行类步骤需先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。
> **本组件迁移轮（20261020_log-timestamp）按任务纪律只执行 §1/§2 的 grep 断言，不执行任何构建与 QEMU 命令**——§2 构建步骤与 §3 运行步骤给后续轮次与环境具备时使用，当前分别以历史证据与 `SKIPPED(env)` 记状态。

## 1. 结构断言：defaults 侧（AC-1 / TP-1）

```bash
cd xiaozhi-esp32-embedded2
# 期望恰两行命中（目标档 + v2 后端）：
grep -nE '^CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y$|^CONFIG_LOG_VERSION_2=y$' sdkconfig.defaults
# 期望返回空（旧档与旧后端均不得生效）：
grep -nE '^CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM=y$|^CONFIG_LOG_VERSION_1=y$' sdkconfig.defaults
# 期望两行命中（defaults 以显式 is not set 压制旧值，配合 §2 双处对齐）：
grep -nE '^# CONFIG_LOG_TIMESTAMP_SOURCE_(SYSTEM|RTOS) is not set$|^# CONFIG_LOG_VERSION_1 is not set$' sdkconfig.defaults
```

- 判读要点：`_SYSTEM` 模式不会误匹配 `_SYSTEM_FULL`（`$` 锚定 + 后缀约束）；行号仅作定位辅助，**不作判据**（生成物行号随 IDF 版本与其它配置项波动，本次已实测漂移）。

## 2. 双处基线一致 + 构建回归（AC-2 / AC-4 / TP-2、TP-4）

```bash
cd xiaozhi-esp32-embedded2
# 2a. sdkconfig（git 跟踪基线）逐档取值——期望恰一档 =y（SYSTEM_FULL），其余四档为 is not set：
grep -nE '^(# )?CONFIG_LOG_TIMESTAMP_SOURCE_(NONE|RTOS|SYSTEM|SYSTEM_FULL|UNIX)(=y| is not set)?$' sdkconfig
# 2b. 后端版本——期望 VERSION_2=y、VERSION_1 is not set、CONFIG_LOG_VERSION=2：
grep -nE '^(# )?CONFIG_LOG_VERSION_(1|2)(=y| is not set)?$|^CONFIG_LOG_VERSION=[0-9]$' sdkconfig
# 2c. 跨文件同值核对（defaults 声明过的符号在两文件须逐字一致，输出全 OK 即 AC-4 PASS）：
for s in CONFIG_LOG_VERSION_2 CONFIG_LOG_VERSION_1 \
         CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM CONFIG_LOG_TIMESTAMP_SOURCE_RTOS; do
  a=$(grep -E "^(# )?$s(=y| is not set)?$" sdkconfig.defaults)
  b=$(grep -E "^(# )?$s(=y| is not set)?$" sdkconfig)
  [ "$a" = "$b" ] && echo "OK    $s" || echo "DRIFT $s  defaults='$a' sdkconfig='$b'"
done
# 2d. 落点红线：业务源码不得卷入日志格式化改动（期望返回空）：
grep -rnE 'esp_log_timestamp_str|log_format_text' main components 2>/dev/null
```

```bash
# 2e. 构建回归闸（本迁移轮禁执行；后续改动本组件时必跑）：
idf.py reconfigure && idf.py build     # 期望 reconfigure 无 choice 冲突、build 退出码 0
```

- 已知 2026-10-21 grep 实测结果：2a 恰 `CONFIG_LOG_TIMESTAMP_SOURCE_SYSTEM_FULL=y` + NONE/RTOS/SYSTEM/UNIX 四档 `is not set`；2b 三项符合期望；2c 五行全 OK；2d 返回空。2e 未执行（纪律约束），构建证据为 2026-09-27 历史轮 `BUILD_EXIT=0`（见 `review/review.md` 与 `specs/changes/20261020_log-timestamp/20261020_log-timestamp_report.md`）。

## 3. 运行级日志格式观测（AC-3 / TP-3 · 条件项，当前未跑）

**环境前提（缺一不可，否则记 `SKIPPED(env)`，不判 FAIL）**：
- IDF v6.0.2 环境已激活，且已有对应构建产物（本组件迁移轮禁构建，故须由具备构建授权的轮次先行产出）。
- 空闲 QEMU 实例：端口只用 **5590–5599** 段（embedded2 `AGENTS.md` 端口纪律；宿主 5555/5557/8088 常为用户实例占用，旧 design 建议的 5595/5597 使用前须先确认空闲）。
- 空 NVS 启动即可观测，无需服务端；**未校时时钟显示 `70-01-01` 起计属预期**（不是缺陷，判定只看格式含日期段）。

**期望观测**：任意 `ESP_LOG*` 行的时间戳字段呈 `YY-MM-DD HH:MM:SS.sss` 两段式（例如 `70-01-01 00:00:04.213`），即日期前缀存在且毫秒为三位；切换前的 `HH:MM:SS.mmm`（无日期）形态不再出现。

```bash
# 取日志后判定（示意；QEMU 启动方式与端口注入按 embedded2 AGENTS/docs 约定执行）：
… | tee /tmp/logts.log
grep -cE '[0-9]{2}-[0-9]{2}-[0-9]{2} [0-9]{2}:[0-9]{2}:[0-9]{2}\.[0-9]{3}' /tmp/logts.log   # 期望 >0
```

- **当前状态：未跑**（2026-09-27 原轮即因宿主 QEMU 环境劣化风险记为可选、不阻塞收敛；2026-10-21 迁移轮同样未跑）。代码级佐证（非运行 PASS 的替代）：IDF v6.0.2 `esp_log_timestamp_str()` 在全量档输出 `YY-MM-DD HH:MM:SS.sss`（`log_timestamp_common.c` 渲染路径 + IDF host_test 正则），见 `./data-model.md` §3。

## 4. 已知环境偏差与回滚提示

- 宿主 QEMU 多实例并存时常端口冲突、AI 侧实例偶发卡 boot 无输出（宿主环境劣化，与本组件配置无关）。
- 只改 defaults 不改 `sdkconfig` → reconfigure 后时间戳源停留旧档（IDF bool choice 局限，机制见 `./data-model.md` §2）：这是本组件最容易复现的"配置漂移"，回归时优先跑 §2c。
- 回滚须两处同回（defaults + sdkconfig），单点回退即产生 §2c 的 `DRIFT`。

## 变更记录

- 20261020_log-timestamp 迁移新建：命令自旧 `spec.md`「验证手段口径」与 `design.md` 测试计划（TP-1~TP-3）迁入；新增 §2c 跨文件同值核对与 §2d 落点红线扫描（承载 D-1 升格的 AC-4），§2e 构建与 §3 运行级在本迁移轮明确标注未执行及其证据口径。

## 工程约束（自 spec.md「工程约束（构建/验证纪律）」迁入，20261028_specs-rewrite）

- **非目标**：完整四位数年份（IDF v6.0.2 内置全量档仅两位年，无公开自定义 API，不做框架私有代码改造）；日志彩色/级别/缓冲等行为切换（`LOG_DEFAULT_LEVEL` 等既有固化项归各自语境，不在本组件）；未校时 `70-01-01` 语义不变。
- **落点红线**：仅动 `sdkconfig.defaults` 日志时间戳段与 `sdkconfig` 对应 choice 行；不动业务源码、不动板级配置。
- 变更记录：
  - 20261020_log-timestamp 新增（原 requirements 范围/非目标章节）
