# specify/implement 完成报告：20261102_dh-lazy-pixel 数字人主题像素按需懒展开（digital-human 组件）
> 组件级变更记录：每次节点收尾追加一轮，不覆盖历史；本文件只记本组件 delta。

## 第 1 轮 · 2026-11-02（specify 回流，关联 20261025_dh-lazy-load / 20261028_dh-pack-shrink）
- 落盘清单：`changes.md` 本需求行；`../../specs/specs/digital-human/specify/spec.md`（F-12 正文增「像素按需展开」+ 边界 + 新增 AC-83/AC-84 + 变更记录）；`specify/design.md`（新增 §8：机制/持有结构/关 cache 红线兼容/预算取值/备选 A/B/C 被否/验证口径/自研合理性）；`specify/data-model.md`（§2 压缩粒度/加载/变更记录改懒展开 + 新增字段）；`changes/20261102_dh-lazy-pixel/requirement.md`
- 执行摘要：判定本需求属**特性级设计变更**（非纯 bug 豁免），回 SPEC 先文档后实现，落组1 specs；姊妹修复①（接收任务栈回片内）属纯 bug、不占本 spec，另在 embedded2/AGENTS.md 内存例外条 + `receive_task_caps` 锁死。

## 第 2 轮 · 2026-11-02（implement，T26-1~T26-6）
- **代码落点**：
  - `rig_types.h`（T26-1）：RigTheme 增 `comp_bufs`/`comp_sizes`/`comp_borrowed`（压缩常驻）、`pix_bufs`（语义改为已展开缓存、装载后全 NULL）、`pix_cached_bytes`/`pix_cache_budget`/`pix_stamp`/`pix_clock`；声明 `RIG_PIX_CACHE_BUDGET_DEFAULT`(2MB) + `rig_image_pixels`/`rig_theme_set_pixel_cache_budget`/`rig_theme_materialize_all`
  - `rig_types.c`（T26-1/T26-6）：`rig_theme_free` 释放 pix_bufs/pix_stamp/comp_bufs（仅 !comp_borrowed 逐块 free）/comp_sizes；**逐块释放前判 `comp_bufs`/`pix_bufs` 非空**（修装载在像素循环前失败时 NULL 解引用崩溃，host ctest 捕获）
  - `rig_pack.c`（T26-2）：像素装载循环改为只保留压缩流常驻（内存模式 `comp_bufs[i]=pack_buf+blob_off+data_off`、`comp_borrowed=true`；流式模式读进独立常驻、`comp_borrowed=false`），不再 inflate、`images[i].rgba=NULL`；新增 `rig_pix_evict_oldest`/`rig_image_pixels`（首次 inflate + LRU + 分配失败兜底全淘汰重试）/`rig_theme_set_pixel_cache_budget`/`rig_theme_materialize_all`
  - `rig_render.c`（T26-3）：两处合成取像素（遮罩层 655、主合成 701）由 `im->rgba` 改 `rig_image_pixels((RigTheme*)t, idx)`（const 入口去 const 传入访问器，DEC-4）
  - `digital_human.cc`（T26-4）：EnsureLoaded 装载成功后按实测空闲 PSRAM 动态调预算（减画布/留 1MB 余量、上限 3MB）
  - 测试（T26-5）：`test_rig_pack_streamed`（`assert_themes_equal` 改非 const、比对前 `materialize_all`）、`test_rig_pack_v3`（`expand_roundtrip`/`real_v3` 先取像/materialize；`corrupt_rejected` 改「装载 OK + 首次取像 NULL」）、`test_rig_render`（`load()` 后 `materialize_all` 供直接 rgba 采样）
- **验证证据**：
  - host 主闸：`test/run_all_host_tests.sh digital_human` **27/27 全绿**（含 `test_digital_human_render_consistency` golden 不退化 → 证懒展开跨端一致 AC-84；`test_rig_pack_streamed` 足迹 → AC-83；T26-6 前 test_rig_pack/streamed SegFault、后修复）
  - 构建：`idf.py build` **Project build complete、EXIT=0**（esp32s3；含 rig_types/rig_pack/rig_render/digital_human 改动）
- **执行摘要**：DEC-3 行为契约变更（装载期不 inflate → 损坏改首次取像暴露）已同步测试；DEC-6 失败路径守护为实现期新发现缺陷并当场修复；姊妹修复①独立锁死。
- 下一步就绪：真机 8MB 接管 footprint 复核（本环境不可达，AC-83 真机侧记复核项、不伪造 PASS）；⑤ 人工终审。

## AC 覆盖表
| AC | 判据要点 | 落点（代码） | 自动判定证据 | 状态 |
| --- | --- | --- | --- | --- |
| AC-83 | 装载结束峰值＝压缩常驻（非展开总量）、单次分配 ≤ 单素材展开 | `rig_pack.c` 装载循环、`rig_types.c` free | `test_rig_pack_streamed`（mock 分配器足迹 + 旧全量路径 NOMEM/新路径成功）27/27 | 已实现（host 验证；真机 footprint 复核项） |
| AC-84 | 懒展开逐字节等价整量展开 + 预算内 LRU 淘汰、渲染仅经访问器取像素 | `rig_pack.c::rig_image_pixels`/`rig_pix_evict_oldest`、`rig_render.c` 两处 | `test_rig_pack_v3`/`test_rig_render` 取像等价 + `test_digital_human_render_consistency` golden 不退化 27/27 | 已实现（host 验证） |

## 缺口分类
- F1 partial（LOW）：AC-83 真机 8MB「是否装下」为 footprint，本环境不可达 → 转 ⑥ 真机复核、不判 FAIL。
- F2 unrequested（正当保留）：DEC-6 `rig_theme_free` 判空守护（坏包拒绝路径崩溃）——实现期由 host ctest 捕获、属本需求新代码路径首次触发，修复正当。
- F3 unrequested（正当保留）：DEC-3 压缩损坏暴露时机从装载期后移到首次取像——懒展开固有结果、已在 spec/测试如实改写。
