# 端到端验证：clock-theme 钟表组件（现状）

> 本份是本组件唯一承载命令与环境限制的地方；`integration-test.md` 断言对应的执行手段在此取用。

## 0. 环境前置

| 项 | 取值 |
| --- | --- |
| IDF 环境 | `source /home/leiyf/.espressif/v6.0.2/esp-idf/export.sh`（v6.0.2） |
| 目标板 | 默认 `qemu`（360×360）；切板用环境变量 `XIAOZHI_BOARD=moe` / `waveshare_amoled_175c` |
| 打包环境 | `conda run -n esp python`（含 numpy 1.26.4 / pillow 11.3.0） |
| 虚拟板端口 | 复用既有 QEMU 启动脚本的端口纪律，避开 5555 / 5557 |
| 圆屏像素验证 | `test/boot/run_clock_ut.sh`（fork QEMU）追加 AC-19 断言：360×360 内切圆外像素与背景一致、圆内有底图与文字；命令与判定沿用该脚本，不新增环境 |
| 三端 IT 环境 | `pnpm test`（mobile）、`pytest tests/test_clock_package_resolve.py`（server，内存 SQLite）、`run_clock_ut.sh`（embedded2，IDF + fork QEMU）分层执行；**真实三进程同时跑通转人工 UAT**，本轮不自行拉起 server / QEMU 常驻进程 |

## 1. host 纯逻辑单测（容器 / 布局 / 星期文本 / 渐变 / 动态 / 动作判定）

```bash
cd xiaozhi-esp32-embedded2
cmake -S test/clock -B /tmp/clock_wire
cmake --build /tmp/clock_wire -j"$(nproc)"
ctest --test-dir /tmp/clock_wire --output-on-failure
```

预期：`test_clock_container` / `test_clock_layout` / `test_clock_theme_field` / `test_clock_face` 全部通过，退出码 0。（单元测试自 `spec.md` 的 AC 就地派生、测试名可 `grep`，存量方法沿用原 UT 编号锚点；跨单元集成点见 `integration-test.md`。）

## 2. 生成出厂主题包

```bash
conda run -n esp python tools/pack_clock_theme.py \
    --art /home/leiyf/esp/moe-catx-20261019/猫咪星期表盘-ESP32S3/art \
    --size 360 --out main/assets/clock/clock.bin
```

预期：输出容器大小与条目清单（单张底图 `bg` + `layout` + `anim` + 遮罩与补丁）；打印整包 CRC32；体积在 1MiB 预算内。

## 3. 设备侧构建

```bash
cd xiaozhi-esp32-embedded2
source /home/leiyf/.espressif/v6.0.2/esp-idf/export.sh
idf.py build
```

预期：构建退出 0；启动时资源镜像包含 `/assets/clock/clock.bin`。

## 4. 虚拟板运行观测（AC-1 / AC-3 / AC-5 / AC-8 / AC-9 / AC-14）

```bash
cd xiaozhi-esp32-embedded2
./run_qemu_5557.sh      # 或既有启动脚本，串口落文件
```

预期日志与画面判据：

- 进入钟表界面态当帧出现底图与时间文本（首帧不等第一个周期）；
- 时间文本逐分推进，且相邻两帧底图动态区有可辨差异；
- 未校时阶段时间行、日期行与星期行均为占位串；校时成功后星期行显示真实星期文本；
- 离开钟表界面态后不再有来自钟表的写入与送显记录。

## 5. 主题更新端到端（AC-11 / AC-12 / AC-13）

1. 起服务端（沿用既有启动方式）并把新容器放到下载路由可访问的位置（录入库表 `t_clock_themes.bin_path`，或按 `data/clock/<主题目录>/clock.bin` 布局）；
2. 经服务端工具下发更新动作，携带**容器地址** `GET /xiaozhi/clock/download/<主题id>`（无 `filename` 段；判据见 `data-model.md` §5.5.1）。下发前可先 curl 该地址自检：响应前 4 字节必为 `CLKP`，拿到 JSON 即路由契约违约（曾发生过：该段返回 `manifest.json` → 设备只报「整包校验失败」）；
3. 设备日志应依次出现：受理更新 → 下载完成 → 校验通过 → 释放旧资源 → 覆盖 → 重新装载；
4. 画面在不重启的情况下呈现新主题底板。

故障注入（对应 UT-29~UT-31 的集成层）：

- 地址不可达：日志出现一次失败，画面保持旧主题；
- 地址返回的不是容器（误指向 `manifest.json` / HTML 错误页）：日志出现一次「整包校验失败」，画面保持旧主题（magic 非 `CLKP` 即容器非法，AC-4/AC-12）；
- 包体超 1MiB：判失败并清理临时文件；
- 下载中重复下发：第二次被拒绝，不叠加流程。

## 6. 主题不可用 → 内置默认主题路径（AC-4）

分别构造四类故障后重新构建并运行：

1. 移除外部包（不存在 `/assets/clock/clock.bin`）；
2. 外部包内容改写破坏（magic 非 `CLKP`、条目越界、版本不符）；
3. 包体完好但 `layout` 顶层缺必需键；
4. 外部包为空文件。

预期：四种情况均**自动改用内置默认主题呈现完整钟面**（含底板、动态与时间/日期/星期文本），不退化成纯文本钟面、不空白、不崩溃，且告警至多一次、不持续刷屏。

## 7. 时区设置验证（20261114_device-timezone · 覆盖 F-3 AC-30~AC-33）

> 前提：先完成本份 §2 出厂主题包与 §3 设备侧构建（时区机制复用同一固件构建通道）。

### 7.1 设备端 TZ 设置与越界（host 纯逻辑）
```bash
cd xiaozhi-esp32-embedded2
cmake -S test/clock -B /tmp/clock_wire
cmake --build /tmp/clock_wire -j"$(nproc)"
ctest --test-dir /tmp/clock_wire --output-on-failure -R clock_timezone
```
预期：`test_clock_timezone`（`UT-53~UT-55`）全绿——TZ 字符串构造（`+480`⇒`UTC-8`、`-300`⇒`UTC+5`、`+330`⇒`UTC-5:30`）、NVS 落点读写、越界（`timezone_offset` 不在 [-86400, 86400]）忽略并维持既有 `TZ`。

### 7.2 重启保持与缺省（AC-31 / AC-33 缺省口径）
- 经 QEMU 持久化镜像（`gen_qemu_flash.sh` 合成含 NVS 分区）下发一次 `self.device.set_timezone(+480)` → 重启 → 启动后 `getenv("TZ")=="UTC-8"` 且钟面按北京时呈现（截屏比对），证明 NVS 持久化生效。
- 无 NVS 时默认 `TZ=UTC-8`（对齐 OTA `timezone_offset=8`）；钟面按 UTC+8 呈现，不再差 8 小时。

### 7.3 移动端保存 → 服务端存储/下发 → 设备生效（IT-16 分层，缺口 0）
- mobile：`pnpm test` 跑 `TimezoneScreen.test.tsx`（AC-13/AC-14：保存触发 `comm.request` 命中 `POST /xiaozhi/timezone`、回写本地 `timezone` 分区、网络桩计数 ≥1）。
- server：`pytest tests/test_timezone.py`（内存 SQLite）断言：落库值 == 入参、对在线设备产生一次 `self.device.set_timezone` 转发、越界返回 `BAD_REQUEST` 且零落库、无默认设备返回 `NO_DEVICE`、设备上线补发一次。
- embedded2：`run_clock_ut.sh` fork QEMU 钩子断言 `getenv("TZ")` 与钟面截屏（AC-30）。
- 真实三进程同时跑通转人工 UAT（同 §0 三端 IT 环境纪律）。
