# quickstart.md — digital-human 公共·可运行端到端验证（产出物 F）

> 本份是设计阶段"怎么验证"的轻量可跑路径；完整系统性用例由 ⑧ 集成测试生成。**判定均为自动**（退出码 / 日志 grep / 文件状态 / 像素断言），禁人工目视。各场景引用的接口契约/结构契约见 `xiaozhi-esp32-embedded2-api.md` / `xiaozhi-esp32-server-api.md` / `xiaozhi-esp32-scripts-api.md` / `data-model.md`（此处只引不抄）。
>
> 环境：embedded2 用 IDF v6.0.2（`. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`，无需 conda）；server 用 conda env `esp`。

## 1. host 纯逻辑主闸（秒级，第一事实源）

```bash
cd xiaozhi-esp32-embedded2
cmake -S test/digital_human -B /tmp/dh && cmake --build /tmp/dh -j && ctest --test-dir /tmp/dh --output-on-failure
cmake -S test/xiaozhi -B /tmp/xz && cmake --build /tmp/xz -j && ctest --test-dir /tmp/xz --output-on-failure
```

预期：退出码 0；当前 15 可执行 / 100+ 用例全绿（映射/表情表/仲裁/接管 owner/槽位/校验/rig pack·rule·render·speech/stage_layout/server_emotion/字段提取）。

## 2. 构建

```bash
cd xiaozhi-esp32-embedded2 && idf.py build
```

预期：零错误零 -Werror；`build/assets.bin` 大小 == 分区表 assets 分区 size；`main/assets/xiaozhi/0/emote.bin` 在位。

## 3. 启动链路（boot test，含自动重试）

```bash
cd xiaozhi-esp32-embedded2 && test/boot/run_boot_test.sh 3
```

断言：零 `abort()` / 零复位循环 / ESP-ROM 恰 1 次 / PSRAM 识别 / 单轮启动 / `dhuman.theme: loaded …emote.bin` / 无 `verify fail|both slots unavailable` / `[dhuman] ready: display=framework active=1` / REPL 三回执（`human on` 接管、`human sad → WRONGED`、`human off` 交还）/ 接管画面 ×1 / 首帧已提交 ×1。宿主 PSRAM 偶发 SIGSEGV时重试机制内消化。

## 4. QEMU 冒烟（AI 端口 5590–5599，避让用户 5555/5557）

```bash
cd xiaozhi-esp32-embedded2
bash gen_qemu_flash.sh          # 离线烤 assets（含 xiaozhi/0/emote.bin）
# 裸 qemu（不经 idf.py qemu——其自身会抢占 serial tcp 单连接），示例：
qemu-system-xtensa -m 16M -machine esp32s3 -nic user \
  -global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=16 \
  -global driver=w25q80,property=size,value=0x1000000 -audio none -display none \
  -drive file=build/qemu_flash.bin,if=mtd,format=raw \
  -serial tcp::5591,server,wait=off        # REPL：等提示符再发命令，发完统一读回显
```

REPL 序列与判定：`human on` → `[dhuman] 接管画面: fg=yes active=1 presenting=1` → `render loop: 首帧已提交`；`human 微笑/委屈/困倦/星星眼` → `EXPRESSION ENTER E%02u` 与映射回执；`human off` → 交还；全程 `Guru Meditation`/`assert failed`/`reboot` 计数 0；`送显在途超 300ms` ≤3 条/5s（无图形消费者下降级路径旁证）。结束经 monitor `Ctrl-A c` + `quit` 优雅退出（防 SIGTERM 丢尾日志假阴性）。

## 5. 主题更新与热替换冒烟（AC-25/AC-29）

```bash
# 宿主静态服务（合法包 + 坏包同目录）
cd <含 paopao_v2.bin 合法包（theme_id 不同）与 paopao_bad.bin（截断/篡改 magic）的目录>
python3 -m http.server 8088
```

设备 REPL（经 slirp `http://10.0.2.2:8088/...`）：`human update http://10.0.2.2:8088/paopao_v2.bin` → 断言 `update start` → `update downloaded <N> bytes` → `update verify ok` → `update committed slot=1` → `reload done slot=1 id=<new>`（不重启生效）；坏 URL / 坏包 → `update failed(...)` + 重启仍原槽 + standby 无 `.tmp`；`human reload` → 本地热替换序列；连续 3 次失败后再 1 次成功仍成功。

## 6. 服务端 pytest

```bash
cd xiaozhi-esp32-server && conda activate esp
pytest tests/test_send_xiaozhi.py tests/test_server_emotion_sync.py -q
```

预期：14 + 4 passed（下发结构/默认 action/异常不抛/MCP/路由/穿越防护/跨仓名字集一致）。

## 7. 工具链与预览

```bash
cd xiaozhi-esp32-scripts/make_human_assets
python3 make_human_assets.py                 # 打包 → 部署 → 校验
python3 pack_rig.py --verify themes/paopao/emote.bin
python3 ../specs 侧夹具脚本（见 xiaozhi-esp32-scripts-api §6，随 specs 走）
cd human_preview && npx tsc --noEmit && node tests/validate.mjs
```

预期：`VERIFY PASS`、退出码 0、tsc 0 错误、全部主题校验通过。

## 8. 环境已知限制（验证前必读，防误判）

| 限制 | 表现 | 处置 |
| --- | --- | --- |
| QEMU 虚拟面板无图形消费者 | `screendump` 帧静止、`送显在途超 300ms` 恒真 | 像素级一律走 host（RigSurface 同一份代码）；QEMU 只做启动链路与"帧已提交"行为断言 |
| QEMU 无 AEC | TTS 回声被 self-mute 拦掉 | 口型联调须 `paplay` 直接注入（避开 TTS 播放窗口）；真实设备有 AEC 无此限 |
| serial tcp server 单连接 | `idf.py qemu` 自身连上后 AI 再连 0 字节回显 | AI 自启用裸 `qemu-system-xtensa`；或确认客户端归属 |
| ESP-IDF printf 不支持 `%f` | 浮点日志错位 | 日志整数化（`rms_x1e4` 等） |
| 真机 175c（16MB flash） | 装不下 5.06MiB 包 + 时钟 + 字体 | 真机构建待压缩/外挂方案（已知限制） |
| 连续热替换 PSRAM 峰值 | 真机 8MB 下第 3 次可能 NO_MEM | 按 F-8 安全降级（不崩不黑屏），重启走双槽回滚兜底 |

## 9. 显示送显优化 UT（QEMU 目标，design §19.4）

`test/boot/run_display_ut.sh` —— 官方栈：`idf.py -DBUILD_TESTS=1 -DTEST_COMPONENTS=board_qemu` 把 `board_qemu/test` 纳入为 `<组件>::test` → Espressif fork QEMU 跑 UT 固件 → Unity 串口输出 → 退出码判定（0=全 PASS）。断言 `FlushFrameRect` 只推 360² 舞台子矩形（53,53,413,413）、`FlushFrame` 仍整屏、源偏移 `y1*width+x1`；当前 **4/4 PASS**，**无需真机 / 图形窗口**（`TriggerFlush` 同步记录子矩形即返回，面板送显 busy-wait 在独立送显任务、不阻塞跑 Unity 的主任务）。UT 用独立 `build_ut` 目录，不污染主 `build/`。

## 10. 数字人渲染 / 送显 UT（QEMU 目标，design §19.5）

`test/boot/run_dh_render_ut.sh` —— 同栈，`-DTEST_COMPONENTS=main -B build_ut_dh`（多测试组件须用 `TEST_COMPONENTS` 隔离，否则两个 `app_main` 链接冲突）。**跟显示相关的验证一律走目标端**：host 上没有 littlefs 取包 / PSRAM 主题解析 / 面板送显，测不到真实链路。当前 **5/5 PASS**：①环境就绪；②逐表情渲染 vs 预览 golden（15/15，分区阈值 + 身份检查）；③**送显内容分块比对**：`FlushFrameRect` 把像素交给面板**之前**捕获「输入到设备的源」（`SetCaptureSink`，等价于在 display.h 送显出口拦截输送内容，不依赖 QEMU 内部），与**渲染结果 `g_stage`** 切成 8×8 小块逐块比对（每块 <10%）—— 参照用渲染结果而非 golden：golden 是 TS 引擎预览，与 rig 渲染本就有局部差异（NEUTRAL 嘴部块达 76%），用 golden 会把渲染差异误判成送显错误；错位/花屏的特征是**每行都规律性高差异**（块差异 80%+）而非只集中某部位；④增量脏区累积 == 整帧、面板脏区内容 == 整帧；⑤**性能与内存回归**：用 `esp_cpu_get_cycle_count()` 量「单帧渲染合成 `render_expression+BlitStrip`」与「播放推进 `rig_rule_play`+`rig_render_clip`+`BlitStrip`」的 CPU 关键路径，并测渲染循环前后 PSRAM free 差值（泄漏）。基线（QEMU @160MHz 虚拟时钟）：单帧渲染合成 ≈0.78s/帧、播放推进 ≈0.16s/帧；阈值设为 3× 基线（400M cycles≈2.5s）作退化警戒线，抓 O(n²)/明显回归。注意 **QEMU 绝对时序不代表真机性能**（TCG 慢 10–50×），真机绝对 fps 须在 175c/moe 用同一测例量；headless QEMU 下 `esp_lcd_panel_draw_bitmap` 的 gfx 握手 busy-wait 会卡死 core1，故性能用例不调 `FlushFrameRect`、只测送显前的渲染+合成段。

## 11. 多主题仓库与用户端切换（20261030_dh-multi-theme，AC-75~79）

> 前置：`conda activate esp`（server，Python 3.10）；路径相对各子工程根。命令随实现校准，以本文件为准、不另抄地方。

```bash
# 1) 生成第二主题（机器人）的源（零第三方依赖，产出入仓）
cd xiaozhi-esp32-scripts/make_human_assets
python3 tools/gen_robot_theme_src.py                      # → themes/robot/{theme.json,assets/*.png,cover.png}

# 2) 打包 + 部署到服务端主题仓库 + 索引登记 + 反向校验（AC-78）
#    --no-deploy：只部署服务端，不动设备出厂活动槽；封面默认取 covers/<id>.png
python3 make_human_assets.py --theme robot --no-deploy \
        --deploy-server-data ../../xiaozhi-esp32-server/data --title 机器人
# 出厂主题连带换代为现行 XZRG v3 包（DEC-26；文件名与组织不变，--server-file 保持 emote）
python3 make_human_assets.py --theme paopao --no-deploy \
        --deploy-server-data ../../xiaozhi-esp32-server/data \
        --server-file emote --title PAOPAO
# 出厂主题封面（主题源里没有独立封面文件，由合成工具产出 covers/paopao.png）
python3 tools/make_theme_cover.py --theme paopao

# 3) 服务端接口行为（AC-75/76/77/78）
cd ../../xiaozhi-esp32-server
pytest tests/test_xiaozhi_theme_repository.py -v

# 4) 移动端列表与切换（AC-79）
cd ../xiaozhi-esp32-mobile
npm test -- __tests__/xiaozhi_theme.test.tsx
npx tsc --noEmit && npm run lint

# 5) IT-9 跨端对齐（服务端清单字段 ↔ 移动端消费字段）
python3 app.py &                    # 服务端起真服务（8000/8003）
cd ../xiaozhi-esp32-mobile && npm run web   # Web 端经 /api 代理访问后端
# 预期：「风格」页数字人主题区块出现两个主题（出厂 + 机器人），选中机器人点应用 →
#       请求打到 /xiaozhi/xiaozhi/update/robot 且带 Bearer；无真实设备时返回 DEVICE_OFFLINE 语义
```

**验收口径**：上述 3/4 为机器自动判定主闸（全绿方判 AC 通过）；第 5 步的设备侧结果（是否真的换脸）依赖真实设备在线，本环境不可达时记 SKIPPED、不判 FAIL、不伪造 PASS。

参考帧由 `xiaozhi-esp32-scripts/make_human_assets/tests/make_preview_golden_pack.py` 生成：16 帧 24bpp BMP（6.0MB）→ RGB565 + zlib **1.05MB** → `EMBED_FILES` 嵌入 UT 固件 → 目标端用 ROM miniz 的 `tinfl_decompress_mem_to_mem` 解压（ROM 版 miniz 关了 zlib 兼容层，`mz_uncompress` 不可用）。golden 更新后重跑该脚本即可，CMake 会因嵌入文件变更自动重编。

## 12. 主题表情卡、标准表情与表情清单动态注入（20261116_standard-emotion-set，AC-105~113）

```bash
# 1) 标准表情真源直读守护（6 档齐备 + 权重区间 + 符号兜底映射 + EMOJI_MAP 退役扫描）
cd ../../xiaozhi-esp32-server
pytest tests/test_server_emotion_sync.py -v

# 2) 打包期卡校验（expr 不存在 / symbol 重复 / standard 清单外 被拒；无 cards 不失败）
cd ../../xiaozhi-esp32-scripts/make_human_assets
python3 pack_rig.py --theme <id>                       # 合法主题：退出码 0
# 注入非法卡（expr 指向不存在的形象）后重跑：期望非零退出码并明确报错（AC-105）

# 3) host 单测（主题卡索引 / 形象名直播 / REPL 按当前主题解析 / 硬编码表退役扫描）
cd ../../xiaozhi-esp32-embedded2
bash test/run_all_host_tests.sh                        # AC-105 / AC-110 / AC-111

# 4) 服务端侧（提示词表情清单按当前主题渲染 + 设备当前主题上报受理）
cd ../../xiaozhi-esp32-server
pytest tests/test_xiaozhi_theme_repository.py tests/test_xiaozhi_theme_progress.py -v

# 5) IT-17 / IT-18 跨端链路
#    IT-17 StandardEmotionContractIT（主题卡 ↔ 解析下发 ↔ 标准表情真源 ↔ 设备直播）
#    IT-18 ThemeExpressionListPromptIT（卡清单登记 ↔ 提示词注入 ↔ 当前主题上报）
#    真机 / QEMU 画面复核与「换主题后提示词即变」复核属环境条件项，记 SKIPPED(env)
```

**验收口径**：第 1~4 步为机器自动判定主闸（全绿方判 AC 通过）；第 5 步的真机复核本环境不可达时记 `SKIPPED(env)`、不判 FAIL、不伪造 PASS。
