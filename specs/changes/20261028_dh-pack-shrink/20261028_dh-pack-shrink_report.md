# specify 完成报告：20261028_dh-pack-shrink 数字人主题包压缩瘦身（digital-human 组件）
> 组件级变更记录：每次 specify 节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta。

## 第 1 轮 · 2026-10-28（修改，关联 20261011_digital-human）
- 落盘清单：`changes.md` 本需求行；`../../specs/specs/digital-human/specify/spec.md`（F-5 改写 + AC-47/48 改写 + 新增 AC-73/74；F-7 AC-70/71 字节数约束更新）；`../../specs/specs/digital-human/specify/integration-test.md (原 spec/testpoints.md 已废止并入)`（+TP-F33/TP-B12/TP-P9）；`../../specs/specs/digital-human/specify/checklists.md` 本需求分节（已闭环）；`changes/20261028_dh-pack-shrink/requirement.md`
- 执行摘要：AI 自查自改 1 轮全过；CHK 2 条（方案取舍、兼容性）已由用户拍板答复（采纳 565+A8 无损变体 + 不向后兼容）；回写触及：F-5 正文、AC-47、AC-48、AC-73、AC-74、AC-70、AC-71
- 下一步就绪：澄清门禁已闭环，可进 plan（接口契约改动：data-model.md §2、embedded2-api.md、scripts-api.md、plan.md 性能目标与已知限制 #2）

## 第 2 轮 · 2026-10-28（plan，契约冻结）
- 落盘清单：`../../specs/specs/digital-human/specify/data-model.md §2`（XZRG v3 字节布局：HDR 64B 不变、Entry format=1、blob 每素材独立 zlib 流、RGB565 小端+A8 3B/px、CRC 覆盖压缩数据、旧 v2 拒绝）；`../../specs/specs/digital-human/specify/xiaozhi-esp32-embedded2-api.md §3.1`（rig_pack v3 解析：inflate + 565→RGBA8888 展开 + 旧 v2 拒绝）；`../../specs/specs/digital-human/specify/xiaozhi-esp32-scripts-api.md §1.3/§1.4/§2.1`（pack_rig v3 产物 + --verify 增压缩损坏/版本拒绝）；`../../specs/specs/digital-human/specify/design.md`（设计思想 v3 / 性能目标 5.06MiB→≤3.0MiB / 宪法符合性补 zlib 复用 / 已知限制 #2 标记已解）
- 执行摘要：DEC-19~23 已列决策项；用户拍板「全部采纳推荐」；设计契约按推荐值落盘并冻结；spec 的 AC-47/AC-71 在 plan 阶段修正口径（565 相对源 888 固有低位损失、仅 565 存储/展开可逆，视觉无损）——已回写 spec
- 下一步就绪：契约冻结，可进 tasks（拆 rig_pack.c inflate+565→888 展开、pack_rig.py 量化+逐素材 zlib、--verify 压缩损坏类、TP 落地）

## 第 3 轮 · 2026-10-28（implement，T23-1~T23-8）
- **代码落点**：
  - `pack_rig.py`（T23-2/3）：`VERSION=3`、`FORMAT_RGB565A8=1`、`quantize_rgba_to_565a8()`、逐素材 `zlib.compress(level 9)` + 4B 对齐填充、`--verify` 增压缩损坏/版本拒绝类
  - `rig_pack.h/.c`（T23-4/5）：常量与判定（`fmt != 1 || dsize > w*h*4 → RIG_ERR_FORMAT`）；新增 `inflate_to_rgba8888()`（`#ifdef ESP_PLATFORM`：设备 **esp_rom ROM tinfl**（`TINFL_FLAG_PARSE_ZLIB_HEADER` 解压标准 zlib 流）/ host zlib）；内存与流模式统一为逐素材独立展开缓冲（w*h*4）；**修复失败路径 use-after-free**（ASan 检出，先 set_err 后释放）
  - `main/CMakeLists.txt`（T23-1 更正）：REQUIRES `esp_rom`（**ESP-IDF 无 zlib 组件，DEC-19 所据事实有误，已回写 data-model**；ROM tinfl 零额外 flash、无自研、包格式不变）
  - 测试（T23-6）：新增 `test_rig_pack_v3.cc`（旧 v2 拒绝 / 压缩损坏 / 展开逐字节==565 量化参考 TP-F33 / 真实包 106 素材）；`test_rig_pack.cc`、`test_rig_pack_streamed.cc` 的 `make_pack` 升级 v3、断言改用 w*h*4；CMake 链接 `z`；`make_rig_fixtures.py` bad_entry_size 改 size 超限
- **验证证据**：
  - 开发机：`pack_rig.py --theme paopao` → **1.15 MB（106 素材）** + `--verify` PASS（AC-74：较 5.06MiB 降 77%，超 ≥40% 目标）
  - host 主闸：**ctest 24/24 PASS（普通 + ASan 双构建）**（AC-47/48/70/71/73 全覆盖）
  - 构建：`XIAOZHI_BOARD=moe idf.py build` PASS（esp32s3）；`assets.bin` 8388608B == 分区声明（TP-P7）；出厂槽已刷 v3 包
  - QEMU 冒烟（T23-8 部分完成）：headless 150s 无 panic/Guru/断言、RGB 链路正常、littlefs 干净挂载；**REPL `human on` 交互断言待补**（host 侧同源断言已绿兜底）
- **执行摘要**：DEC-19 实现期事实更正（zlib 组件不存在 → esp_rom ROM tinfl，包格式不变）；压缩流 4B 对齐填充保持 data-model 契约；use-after-free 为既有隐患（新路径首次触发）已修
- 下一步就绪：进 converge（对照 AC 覆盖表核验；T23-8 REPL 断言与实机 ROM tinfl 时延复核为遗留观察项）

## 第 4 轮 · 2026-10-28（converge，交付归档）
- **核验**：AC 7/7 覆盖（6 条有带 AC 号测试方法、AC-74 为 TP-P9 构建期证据）；TP-F33/B12/P9 落点齐；五件套与实现一致；`checklist.md` 无本需求残留；`tasks.md` T23-1~7 [x] 带证据。缺口全部 LOW：F1 partial（T23-8 REPL 断言，host 同源已绿兜底，遗留条件项）、F2/F3 unrequested（UAF 修复、4B 对齐填充，均正当保留）。
- **归档**：`changes.md` 本需求置**已交付（VERIFY PASS + 条件项）**——参照 20261024/25 先例；T23 分节因 T23-8 未闭环**保留不清**（未交付完的分节不得清除，T23-8 闭环时再清）。
- **反馈沉淀（复盘用）**：① DEC-19 技术选型推荐（"ESP-IDF 内置 zlib 组件"）未经平台事实查证即落推荐——同类教训：plan 阶段涉及具体组件/库存在性的推荐，应先 `ls components` / grep 验证再写，避免实现期返工；② 既有 use-after-free 靠 ASan 构建暴露——建议 rig 模块 host 主闸常态加 ASan 跑一遍（本次已验证双构建可行，成本 ~2s）。
