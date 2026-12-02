# quickstart：sleep 睡眠模式组件 · 可运行端到端验证

> **测试追溯指针**：本文件中的 `UT-n` 指向 `unittest.md` 的白盒测试设计（U-n 被测单元 / UT-n 用例 / 覆盖对账表）；保留的 `TP-n` 为原编号，对照见该文件「原 TP」列。

> 轻量可跑路径；系统性用例归 ⑧ 集成测试。命令真源在本份；specify/ 各份只引用不复制。

## 1. 前置条件

- IDF 环境：`. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`（工程配置 python 若报错，用配置时 python 显式调 `python $IDF_PATH/tools/idf.py`，勿 fullclean）。
- 资产就位：`main/assets/sleep/0/KEEP.md` 与 `main/assets/sleep/1/KEEP.md` 占位文件已就位（出厂不预制主题包）；主题包运行期由服务端经 `/xiaozhi/sleep/download/{scene_id}/...` 下发、写入对应槽；运行 `du -sb main/assets` 对拍 ≤ assets 分区新几何（10.35 MB）。
- 主题包字节一致性核验（条件项）：服务端托管资源与参考工程 `face/sleep/` 对应文件一致（下载后落地校验）。

## 2. 开发机纯逻辑单测（host，无板级依赖）

- 引擎渲染确定性：同 `t_ms` 两次 `sfx_render` 输出逐像素一致；脏矩形集合稳定（新增用例 `test/sleep/test_sleep_fx_render.cc`，CTest）。
- 命令解析：4 命令 JSON/短形式等价对、越界拒绝、坏输入不崩溃（`test/sleep/test_sleep_command.cc`）。
- 场景映射与回落：manifest url → 场景标识推导、未知回落默认（`test/sleep/test_sleep_scene_map.cc`）。
- 运行：工程 test 目录既有 host 构建流程（cmake + ctest）；断言口径对齐 spec AC-6（F-1）/AC-1/AC-4（F-3）/AC-2（F-5）。

## 3. 构建（双板）

```bash
# 虚拟板（默认板，验证载体）
idf.py build
# MOE-CAT XD（主目标）
XIAOZHI_BOARD=moe idf.py set-target esp32s3   # 首次切板后按 per-board sdkconfig 纪律
XIAOZHI_BOARD=moe idf.py build
```

- 预期：两板退出码 0；默认 qemu 板回归（时钟/唤醒冒烟）不破坏；`sleep_fx.c` 以 `-Wno-error` 之外保持严格编译（对齐 digital_human 纯 C 文件的既有处置仅在必要时）。
- 资产镜像：`build/assets.bin` 体积 = 新分区几何（mkstorageimg 超容即失败，属预期保护）。

## 4. QEMU 运行观测（表盘 + 命令 + 上报）

- 启动：沿用工程既有 QEMU 运行脚本（双串口 5555 监视 + 5557 REPL；避开 5555/5557 冲突用替代端口段时登记）。
- 观测序列（REPL 5557）：
  1. `sleep long` → 日志/画面：进入睡眠态、表盘首帧（已下载主题 JPEG 解码 ≤3s，未下载则纯时钟呈现）、动画帧计数增长；上行抓取 `notifications/sleep-state-changed{playing,start}`。
  2. `sleep click` → 场景切换、时间轴复位；上行 `playing`（scene_id 更新）。
  3. `sleep long` → 退出、恢复钟表界面、上行 `stopped,button`。
  4. `sleep volume 40` / `sleep brightness 50` / `sleep timer 1` / `sleep screen off` → 应答 `{"ok":true}`；`timer 1` 约 60s 后自动退出并上报 `stopped,timeout`。
  5. 越界：`volume 101`/`timer 1441` → `bad_value`；`foo` → `bad_cmd`。
  6. 音频按 route 分流（跟小智一样）：服务端可达时 `self.sleep.start` → 设备进入睡眠态并以 `SubscribeAudio(kAudioRouteSleepMusic, …)` 订阅独立睡眠音频管线（route 0 小智对话照常；运行观测睡眠管线解码计数增长）；唤醒（wake 词/等价事件）→ `UnsubscribeAudio(kAudioRouteSleepMusic)` 退订、睡眠管线静默 duck、对话 route 0 不受影响；对话结束回睡眠态 → 重新订阅、服务端续泵续播（F-2 AC-6）。
- 表盘帧输出：QEMU 显示通路抓帧（工程既有帧dump手段）与开发机引擎输出对拍（同 t_ms 脏矩形区域像素一致）。
- 服务端协议路径（条件项）：真实服务端可达时，手机/接口触发 `self.sleep.start` → 设备受理应答时序（立即 accepted）+ `music start` 后服务端 `sleepMusicPump` 以 `build_audio_frame(pkt, kAudioRouteSleepMusic)` 发带路由帧、设备 transport 按 route 分发到独立睡眠管线播出 + 唤醒 duck/resume 序列；不可达记 SKIPPED，不判 FAIL。

## 4.5 增轮能力验证（主题扩展 / 配置 / 定时进入 / 云端入口）

- 主题动态发现/下载/热替换：服务端 `/xiaozhi/sleep/list` 新增一条主题条目（含 `theme_pack_url`）→ 设备 `Discover` 缓存 → QEMU 睡眠态中 `sleep click` 循环/或 `self.sleep.scene id=<新id>` 触发下载并呈现；模拟服务端 `xiaozhi` 消息 `action=update_sleep_theme` 推送 → 设备下载+翻槽+热替换（不重启）并即时生效（F-1 AC-9/AC-10、F-5 AC-13）；清空调试已下载主题包 → 纯时钟呈现兜底（F-1 AC-11）。（下载地址以服务端 `theme_pack_url`/推送直链为权威，设备不再拼装 OTA 基址，2026-11-05 纠正）
- 配置工具：模拟云端调用 `self.sleep.config`（theme/duration/brightness/auto_enter/auto_enter_hhmm）→ 应答含生效值快照 → 重启后取值保持；非法值（未知主题/1441 分钟/101 亮度/`24:00`）逐字段拒绝且原值保持（TP-F42/TP-B12/TP-B13）。
- 定时进入：配置 `auto_enter=true`+`auto_enter_hhmm=<当前时刻+1分钟>` → 到点非会话态自动进入睡眠并上报 playing/start；会话态到点跳过（不结束会话）；未校时不触发（TP-F47/TP-F48/TP-B14）。
- 云端入口：虚拟板模拟云端工具调用 `self.sleep.enter` / `self.sleep.exit` / `self.sleep.scene`（含 id 与 step 两种）→ 与本地入口同等效果；工具出现在工具集合快照中（TP-F41/TP-F43）。

## 5. 服务端子工程（xiaozhi-esp32-server）验证

> 接口契约见 `xiaozhi-server-api.md`，资源托管见 `data-model.md` §6。

### 5.1 单元测试（最快，不依赖资源就位）

```bash
cd xiaozhi-esp32-server
/home/leiyf/.conda/envs/esp/bin/python -m pytest tests/test_sleep_theme_push.py -v
```

预期全绿：`update_sleep_theme` 工具注册与 url 校验、推送报文结构（`type=xiaozhi` / `action=update_sleep_theme` / `url` / `session_id`）、既有数字人 `action=update` 不回归、`SLEEP_MUSIC_ROUTE_ID=2` 与帧头（type=0 / route=2 / 长度大端）、voice route 0 不回归。

### 5.2 托管资源就位（data-model §6 缺口①）

```bash
SRC=/home/leiyf/esp/moe-catx-20261019/sleep-os/assets
DST=xiaozhi-esp32-server/data/sleep/rain
cp "$SRC/sleep_rain.jpg" "$SRC/sleep_rain.fxz" "$DST/"
```

并在 `data/sleep/index.json` 的 `assets[]` 登记该场景（`id`/`name`/`path`/`cover`；`theme_pack_url` 运行时生成，不写死）。

### 5.3 打包主题包 `.stpk`（缺口②，工具待实现）

```bash
cd xiaozhi-esp32-server
python tools/sleep/pack_sleep_theme.py --scene rain --out data/sleep/rain/sleep_rain.stpk
```

预期：输出 `.stpk`，自校验通过（magic `SLPK` / version 1 / count=2 / 条目 CRC / 整包 CRC）。

### 5.4 接口与音乐路由

```bash
# 清单含 theme_pack_url
curl -s http://127.0.0.1:8003/xiaozhi/sleep/list | python -m json.tool
# 下载可达 / 防穿越
curl -sI http://127.0.0.1:8003/xiaozhi/sleep/download/rain/sleep_rain.jpg     # 200
curl -sI "http://127.0.0.1:8003/xiaozhi/sleep/download/rain/../index.json"      # 拒绝
```

音乐帧路由（联调）：设备进入睡眠态后抓下行 WebSocket 二进制，首字节 `0x00`、第二字节 `2`、第 3-4 字节为净荷长度大端；设备侧 `SubscribeAudio(2, …)` 应收到并解码播出。

## 6. MOE-CAT XD 真机（条件项）

- 烧录：**整片烧录**（分区表几何已变，OTA 不能跨表升级）：`idf.py flash` + assets 镜像烧录（打印命令含 sleep 资产偏移）。
- 观测：BOOT 长按进入/退出；单击切场景；USB 串口（Serial/JTAG）命令 `@DC {...}` 应答；服务端音乐流出声试听（UT-7 条件项，无实物记未执行）。

## 6. 通过判据（对齐 spec 验证状态汇总）

- host 单测全绿；双板构建退出码 0；QEMU 序列 1~5 全过；上行报文三字段完整；真机项按条件项登记。

## 7. Moe-Cat 移动端子工程验证（20261102_moecat-sleep 并入轮 · 对应 F-8 / IP-11）

> 命令均在 `xiaozhi-esp32-mobile/` 内执行（Node ≥ 22.11，先 `npm install`）。自动判据 = L1 jest + L2 tsc/lint + S 系静态扫描；手验 = Web 冒烟。

### 7.1 命令总表

| 组 | 命令 | 判据 |
| --- | --- | --- |
| L1 单测（MoeCat-AC 派生，测试名带 AC 号） | `npm test -- __tests__/sleep` | 全绿 |
| L1 集成 IT-11 | `npm test -- __tests__/sleep/it` | 全绿（六组断言） |
| L1 全量回归 | `npm test` | 既有用例 0 新增失败 |
| L2 类型 / 规范 | `npx tsc --noEmit`、`npm run lint` | 0 错 / 0 新增告警 |
| L3 冒烟 | `npm run web` | P-M1 目视对照 |

### 7.2 静态扫描（S 系，机判；对象 = `src/moecat/sleep/` 页面与组件文件）

| 编号 | 对象 | 判据 |
| --- | --- | --- |
| S-M1 | 色值字面量（`#hex` / `rgba?(`） | 0（令牌单源；豁免仅机制层 values.ts） |
| S-M2 | 用户可见文案字面量 | 0（豁免 `i18n/locales/*.ts`） |
| S-M3 | 帧 / 通道 / 命令名 / 网络原语 / 定时器 / 分区直写（页面文件）：`t:'evt'`/`PushFrame`/`'net'`/`'sim'`/`createChannel`/`WebSocket`/`fetch`/`sleep_timer`/`play_noise`/`noise_pause`/`noise_resume`/`noise_stop`/`set_sleep_theme`/`setInterval`/`setTimeout`/`store.write('sleep'` | 0（定时器与分区写入仅允许在登记模块 `state.ts`，F-8/AC-19） |
| S-M4 | 登记点核对（注册表 `Sleep` 行 / `sleep` 分区 / `sleep` 事件 / 7 项资源 / `sleep.*` 键集 owner） | 各恰 1 处 |

### 7.3 手验

- **P-M1 Web 冒烟**：`npm run web` → 登录 → 睡眠 Tab：六区块齐备、初始 60 分钟 / 雨声 / 星空 / 未播放；点 30 档选中态迁移 + 播放条重置；点海浪 → 播放条联动；点暂停/停止图标切换；点屏幕主题 → 睡眠屏幕主题屏（本组件）且返回状态保持；切其它 Tab 回睡眠状态保持。

### 7.4 IT 清单

- IT-1~IT-10（设备端/服务端，见上文）；IT-11 `MoeCatSleepScreenIT`（`integration-test.md` IP-11，六组断言）。

## 8. 三端真实 E2E 联调（20261108_sleep-real-e2e · 判据命令唯一落点）

> **测试进程自行拉起 / 停止真实服务端全栈与 QEMU**（用户 CHK-6 / DEC-6），不依赖外部预置环境、不劫持使用者已在跑的实例；环境任一真实环节缺失即判 **FAIL**，不记 `SKIPPED`、不以 host 单测 / 契约对拍 / 构建成功顶替（F-9/AC-8、IT-12）。单测用 `sim`，集成测试串通全链路、用真实数据（CHK-2）。精确脚本名与参数在 ③ IMPLEMENT 按答复回填。

### 8.1 前置可达性校验（由 IT 的起停 fixture 在拉起前后各执行一次）

```bash
python3 -c 'import socket; print([(p, socket.socket().connect_ex(("127.0.0.1", p)) == 0) for p in (18200, 18203, 5597)])'
pgrep -af "app.py|qemu-system-xtensa"
```

预期：18200 / 18203 / 5597 **全部空闲**（这三个端口由 IT fixture 自行拉起，宿主既有 8000/8003/8103 一律不劫持）；QEMU 二进制 `/home/leiyf/esp/qemu/build/qemu-system-xtensa` 与 `build-it/qemu_flash.bin` 镜像须存在，缺即 FAIL。

### 8.2 测试进程自启动环境（pytest 起停 fixture，用户 2026-11-08 CHK-6 / DEC-6 答复）

```bash
cd xiaozhi-esp32-embedded2
. /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh
XIAOZHI_BOARD=qemu idf.py -B build-it build
BUILD=build-it SKIP_ASSETS=1 ./gen_qemu_flash.sh
# QEMU 由 fixture 以 -nic user + -serial tcp::5597,server,wait=off 拉起，勿占 5555/5557/5901
```

fixture（`tests/it/conftest.py::real_env`）依次：① 校验 18200 / 18203 / 5597 空闲、QEMU 二进制与镜像可用；② 临时把板级 `sdkconfig_qemu` 的 `CONFIG_OTA_URL` 端口改为 `10.0.2.2:18203` 并用 `XIAOZHI_BOARD=qemu idf.py -B build-it build` 重编（构建会重新 configure，直接改 `build-it/config/sdkconfig.h` 会被还原），构建完逐字恢复 `sdkconfig_qemu`；slirp 默认把访客 `10.0.2.2:<port>` 转发到宿主同端口，无需 `guestfwd`（显式 guestfwd 与内置 `10.0.2.2` 规则冲突）；③ 运行期改 `data/.config.yaml`（`websocket` / `vision_explain` 指向 `10.0.2.2`、端口 18200/18203，追加 `app_ws.auth_timeout=5` / `activity_timeout=300`；密钥等其它字段零改动，teardown 逐字恢复），并以 `XIAOZHI_DATABASE_URL` 指向独立 `data/it_evidence/it_sleep.db`、`XIAOZHI_JWT_SECRET` 注入测试密钥后拉起真实 `app.py`；④ 启动 QEMU 真实固件，经既有登录 / 绑定接口打通真实登录态与默认设备、等真实 app WS 认证成功；⑤ 执行 IT-12（服务端定时用例每 10s 由真实客户端发 `{"t":"ping"}` 保活，避免 60s 活性窗口断连吞掉停播帧）；⑥ 无论成败停止所起进程、逐字恢复配置与板级 sdkconfig。上面的人工命令为排障兜底，不作为判据入口。

### 8.3 真实三端 IT（唯一判据入口）

```bash
cd xiaozhi-esp32-server
/home/leiyf/.conda/envs/esp/bin/python -m pytest tests/it/test_sleep_real_three_end.py -v
```

判据：IT-12 **12 组断言**全过（实测 `12 passed in 122.93s`），证据落 `data/it_evidence/`：`http_calls.jsonl`（真实响应字节）、`server_stdout.log`（真实下发日志）、`qemu_uart0.log`（QEMU 上行 `sleep-state-changed`）、`app_ws_frames.jsonl`（真实 `sleep` 帧）、`process_timestamps.json`（三端进程同窗）、`firmware_build.log` / `qemu_stderr.log`；覆盖两个各有真实 `manifest.json` 的场景、主题三态下发、服务端定时到点停播、设备登录态，设备离线 / 无 JWT 两个负例真实复现。

### 8.4 回退

由 fixture 在 teardown 自动完成：停 QEMU 与所起服务端 → `data/.config.yaml` 逐字恢复 → `sdkconfig_qemu` 逐字恢复（仅构建期临时改过 OTA 端口）→ 独立 `it_sleep.db` 随下次运行重建，既有 `xiaozhi.db` 零污染 → 释放 18200/18203/5597；`sim` 装配回归套件保持不动。异常中断时按本节命令手工兜底。

### 8.5 条件项（不判 FAIL，但不得混入 IT-12 结论）

物理真机、真机音频试听、真机手势、其余五场景真实资源、iOS / Android 真机。

### 8.6 20261110_sleep-playback-controls 判据命令（设计冻结待确认，③ IMPLEMENT 后启用）

- 服务端集成：`python -m pytest tests/test_sleep_playback_controls_it.py -v`
- 移动端：`./node_modules/.bin/jest __tests__/it/SleepPlaybackControlsIT.test.tsx __tests__/sleep --runInBand`
- 类型/静态：`./node_modules/.bin/tsc --noEmit`（本轮文件零新增错误）、`./node_modules/.bin/eslint src/moecat/sleep`
- 全量回归：`npm test`（与主干基线对账，零新增失败）；端口纪律：自起服务仅用系统分配空闲端口，严禁 8000/8003/8013，数据库用独立临时库。
