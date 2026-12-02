# 运行与验证：moecat-ai（三端）

> 本份是执行手段索引（命令、条件项、静态扫描口径）；**做什么**在 `spec.md`，**怎么接**在一份 `-api.md`（服务端；设备端契约已由 `sound-volume` / `screen-brightness` / `ambient-light` 各自的 `xiaozhi-esp32-embedded2-api.md` 交付，本组件设备端零改动，见 `design.md` D-CHA-04 / CHK-2 闭环）/ `data-model.md` / `-ui.md`（移动端不设 `-api.md`），**接起来对不对**在 `integration-test.md`。
> **状态**：**frozen（契约冻结 2026-11-07，闭环轮改拉取口径）；命令供 ③ IMPLEMENT 与 ④ 审核执行；⑤ 验收纠偏回流轮（2026-11-07，UI-CHA-08）已同步，命令与集成点矩阵零变更**。

## 1. 三端本地验证命令

### 1.1 `xiaozhi-esp32-mobile`

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-mobile
npx tsc --noEmit          # 类型检查：分区类型、五端点参数、方言枚举
npm test                  # Jest：AC 派生单测 + *IT
npm run lint              # ESLint：无 fetch/WebSocket/帧/文案/色值字面量
```

### 1.2 `xiaozhi-esp32-server`

```bash
cd /home/leiyf/esp/xiaozhi-esp32-event/xiaozhi-esp32-server
conda activate esp
python -m pytest tests/test_ai_settings.py -q    # 端点 / 聚合 / 零存储测试（含 *IT）
```

### 1.3 `xiaozhi-esp32-embedded2`（本组件零改动，不执行；条件项保留）

```bash
# 设备端契约已由 20261106_split-device-settings 批1 交付并有 host 测试；
# 本组件集成测试以桩回放其真实回包文本格式消费契约（integration-test.md §1），无设备端任务。
# 若需回归确认（可选）：cd xiaozhi-esp32-embedded2 && ./test/run_all_host_tests.sh sound_volume screen_brightness ambient_light
```

> **QEMU 端口纪律（工程规则，最高优先级）**：用户运行时 QEMU 固定占用 5555（console/monitor）与 5557（REPL/UART1）。AI 自行启动 QEMU 做验证 / 复现时**严禁使用这两个端口**，改用 5590–5599 段（如 5595 / 5597），且 `-serial tcp::<port>` 同样避开；不手动拼镜像、不抢用户端口。QEMU 参数只看 `.vscode/settings.json` 的 `idf.qemuExtraArgs`。

### 1.4 真实链路档（IP-9 / IT-9，TC-CHA-09）

```bash
# ① 真实服务端（单进程：8000 设备 WS + 8003 HTTP；独立可重置 IT 库，不碰 data/xiaozhi.db）
cd <worktree>/xiaozhi-esp32-server
#   data/.config.yaml 的 server.websocket 需临时指向 QEMU slirp 可达地址：
#   websocket: ws://10.0.2.2:8000/xiaozhi/v1/（跑完还原）
XIAOZHI_DATABASE_URL="sqlite:///data/moecat_ait.db" python app.py

# ② 种子（真实 HTTP）：login（任意 6 位 code）→ bind 设备 000000000003（首台自动 is_default）
# ③ 真实设备：QEMU 板真固件（XIAOZHI_BOARD=qemu idf.py build 自动产出 build-qemu-ai/qemu_flash.bin），
#    qemu-system-xtensa 直启，串口/monitor/hostfwd 用 5595/5597/5599/8098（避开 5555/5556/5557/8088/5901）
# ④ 移动端真实链路 IT（环境不具备时自动整组 skip）
cd <worktree>/xiaozhi-esp32-mobile
MOECAT_REAL_SERVER_BASE_URL=http://127.0.0.1:8003 \
npx jest __tests__/ai/it/MoeCatAiRealLinkIT.test.tsx
#   设备离线失败档：MOECAT_AIT_DEVICE_EXPECT=offline（真实停掉 QEMU 后跑）
```

## 2. 验证清单（对照 AC，供阶段 C 做差）

- [ ] AC-1~AC-3：音量请求参数 / 120ms 合并 / 无乐观更新 / 离线失败态与只读（IT-1、IT-4、IT-5、IT-7）
- [ ] AC-4~AC-6：亮度请求 / 单项更新不串扰 / 越界夹紧（IT-1、IT-3、IT-4、IT-7）
- [ ] AC-7~AC-9：RGB 三通道单次请求 / 整体回填 / 坏载荷不污染（IT-1、IT-2、IT-5）
- [ ] AC-10~AC-12：方言 7 卡 / 选中态由回显写入 / 非法枚举拒绝（IT-3、IT-5、IT-6）
- [ ] AC-13~AC-14：非中文提示卡 + 跳转 / 语言分区只读（IT-6）
- [ ] AC-15~AC-17：设备端 NVS 重启不丢（独立组件已交付，本组件读回验证）/ 服务端零表零列零迁移零缓存 / 写失败错误回执转失败态（IT-1、IT-2、IT-8）
- [ ] AC-18~AC-20：进屏聚合取值 / 单项应答只更对应项与屏外不取值 / 末值收敛（IT-2、IT-4、IT-5、IT-7）
- [ ] AC-21~AC-23：首屏未知态 / 重进屏与服务端重启重放 / 离线未知态只读与恢复（IT-5、IT-8）
- [ ] AC-24~AC-27：通道零感知 / 文案色值零字面量 / 语言只读 / 坏响应忽略计数（IT-4、IT-5、IT-6）
- [ ] 静态扫描：新增页面目录内 `fetch` / `WebSocket` / 帧结构 / 通道类型字面量命中数 0；用户可见文案与色值字面量命中数 0；`write('language'` 命中数 0
- [ ] 静态扫描（服务端）：`sql/migrations/` 新增脚本数 0、`models.py` 新增字段数 0、`sql/schema.sql` 差异 0、以 `deviceId` 为键的状态缓存命中数 0

## 3. IT 执行清单（`integration-test.md` 的 8 条）

| IT | 集成点 | 端 | 阶段 C 回填 |
|---|---|---|---|
| IT-1 | IP-1 set 端点 → 写入工具 → 确认值 | server | `TestAiSettingsWriteIT` / **PASS（2026-11-07）** |
| IT-2 | IP-2 GET 聚合 → 读取工具 ×3 → 聚合响应 | server | `TestAiSettingsFetchIT` / **PASS（2026-11-07）** |
| IT-3 | IP-3 参数校验 ↔ 失败态 ↔ 零落库 | server | `TestAiSettingsEndpointGuardIT` / **PASS（2026-11-07）** |
| IT-4 | IP-4 控件 → 请求封装 → 端点参数 | mobile | `MoeCatAiScreenIT.test.tsx`（IT-4 组）/ **PASS（2026-11-07）** |
| IT-5 | IP-5 响应回填 → 分区 → 屏 | mobile | `MoeCatAiScreenIT.test.tsx`（IP-5 组）/ **PASS（2026-11-07）** |
| IT-6 | IP-6 语言分支 | mobile | `MoeCatAiScreenIT.test.tsx`（IP-6 组）/ **PASS（2026-11-07）** |
| IT-7 | IP-7 三端闭环（契约 fixture） | 跨子工程 | server `TestAiSettingsWriteIT` + mobile `MoeCatAiSettingsChainIT.test.tsx` / **PASS（2026-11-07）** |
| IT-8 | IP-8 零存储重进屏 / 重启重放 | 跨子工程 | `TestZeroStorageReplayIT` / **PASS（2026-11-07）** |
| IT-9 | IP-9 三端真实链路闭环【真实链路档】 | 跨子工程 | `MoeCatAiRealLinkIT.test.tsx` / **PASS（2026-11-08，真实服务端 + QEMU 真固件：在线 3/3、服务端重启重放 3/3、离线档 1/1、设备冷启动持久读回 + 恢复复跑 3/3）** |

## 4. 条件项与跳过口径

| 条件项 | 当前状态 | 处置 |
|---|---|---|
| 真实三端网络联调（真实设备 + 真实服务端 + 真机 App） | 真实链路档已实跑（IT-9，2026-11-08：真实服务端 + QEMU 真固件 + 真实渲染 AIScreen）；**真机 App 目视**仍需用户侧环境 | 真机 App 目视转 ⑤ UAT；真实链路档可按 §1.4 随时复跑 |
| QEMU 目标端 / 真机运行级 | 本组件设备端零改动；需用户侧环境 | 按 §1.3 端口纪律执行；跳过须在交付报告写「跳过 N 条 + 原因」 |
| 亮度 / RGB / 方言硬件生效；方言设备端存储 | 板级无接口 / 方言工具归批 3（INV-6，AC-8 / AC-10 已标部分不做） | 板级 / 批 3 落地后回本组件追加 AC / IT |
| 三端实机目视（iOS / Android / Web） | — | ⑤ 用户验收测试人工执行 |

**跳过 ≠ 通过**：任何 IT 在阶段 C 前从未实跑，不得判「已覆盖」；交付报告须逐条列 PASS / FAIL / SKIPPED 及原因。

## 5. 变更记录

- `20261102_moecat-ai` 真实链路轮（2026-11-08，TC-CHA-09）：§1.4 新增真实链路档命令（独立 IT 库 / 10.0.2.2 websocket 临时口径 / QEMU 端口 5595 段 / IT 运行法）；§3 补 IT-9 行并回填 PASS；§4 条件项首行改写（真实链路档已实跑，真机 App 目视归 ⑤）。实跑暴露三类跨端缺陷并修复（服务端 RGB 回执尾注解析 / 设备端 NVS 键长 / 设备端 PSRAM 栈任务 NVS 读），详见 `integration-test.md` IP-9 节。

- `20261102_moecat-ai` ⑤ 验收纠偏回流（2026-11-07，F-CHA-05 / UI-CHA-08）：只读态改纯视觉（零状态文案、删 `ai.offline` 键）、原型几何全量对齐 + 进度条手势坐标缺陷修复；§1 命令与 §3 IT 清单零变更（IP-5 断言口径改写见 `integration-test.md` TC-CHA-08）；新增 `__tests__/ai/slider-gesture.test.tsx` 缺陷驱动单测纳入 `npx jest __tests__/ai`。机器证据：定向 49/49、关联 66/66、全量 355 passed/0 failed、`tsc` 0 错、定向 lint 0 problems。

- `20261102_moecat-ai` 闭环轮（2026-11-07）：链路改拉取口径——§1.3 设备端改「零改动不执行」、§2 验证清单 AC 回链按新矩阵更新、§3 IT 清单重排为 8 条；命令零变更。（TC-CHA-07）
- `20261102_moecat-ai` 用户纠偏（2026-11-05）：移动端不设 `-api.md`，header 份数口径改为单份 api 份。（D-CHA-03）
- `20261102_moecat-ai` 纠偏轮重做（2026-11-05）：由「仅移动端 Jest / tsc / lint」扩为三端命令与 AC 全覆盖清单；补 IT 执行表、条件项、QEMU 端口纪律与零存储静态扫描口径。（TC-CHA-06）
- `20261102_moecat-ai` 首轮建立（2026-11-05）：仅移动端验证清单；该轮产物已按上条整份重做，历史看 git。
