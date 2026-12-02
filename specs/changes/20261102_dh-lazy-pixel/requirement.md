# 需求规格：数字人主题像素按需懒展开（压缩流常驻 + 预算内 LRU）

## 0. 需求元信息
- 变更来源：运行期崩溃日志排障（数字人接管时 `load fail /assets/xiaozhi/0/emote.bin(内存不足)` → `ESP_ERR_NO_MEM` → 降级无画面）。属 20261028_dh-pack-shrink / 20261025_dh-lazy-load 之后的残余失效。
- 类型：修改已有（digital-human 组件像素装载 F-12 换代：装载期全量展开 → 懒展开）
- 关联需求：20261025_dh-lazy-load（重量级资源延迟加载）、20261028_dh-pack-shrink（565+A8+zlib 压缩，包 1.15MB）、AC-70/AC-71（分段流式装载）
- 影响的聚合根 specs 清单：`specs/specs/digital-human/`（修改）
- 状态：进行中（完工后由 converge 更新 changes.md 状态）
- 姊妹修复（同一崩溃日志的另一半，纯 bug、不占本需求 spec）：① `esp_tcp.cc`/`esp_ssl.cc` 接收任务栈回片内（`decide_receive_task_stack_domain`），修 `esp_task_stack_is_sane_cache_disabled` 断言复位；已锁 `test/receive_task_caps/` + `check_task_caps.sh` 规则4 + AGENTS.md 内存例外条。

## 1. 原始需求
- 让数字人主题能真正加载进 8MB PSRAM 并在接管峰值不 `NO_MEM`：消除「装载期把 106 素材全量展开为 RGBA8888 常驻」（实测展开总量 ≈4.87MB + 画布 2×≈0.5MB ≈ 5.9MB，超扣除常驻后的余量 ≈5.5MB）。
- 方案（用户拍板「都做」）：① 装载期**只保留压缩字节流常驻**（内存模式指针落在整包缓冲内、流式模式逐素材独立常驻，均为压缩量级 ≈包体积），不再逐素材 inflate，`images[i].rgba` 首次取用前保持 NULL；② 渲染合成经 `rig_image_pixels(t, idx)` **按需 inflate** 展开回 RGBA8888、写入工作集缓存；③ 缓存超**字节预算**按 **LRU 淘汰**最旧展开缓冲，下次取用重展开（复用同一 `inflate_to_rgba8888`，逐字节等价，跨端 golden 不退化）；④ 固件侧按实测空闲 PSRAM 动态设定预算。

## 2. 业务影响面
| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| digital-human | 装载 `rig_pack.c`（像素循环 + 访问器） | 设备固件 | 高 | 装载期不再 inflate；损坏暴露时机后移到首次取像 |
| digital-human | 结构 `rig_types.h/.c`（RigTheme + free） | 设备固件 | 中 | 增压缩常驻/展开缓存字段与释放；失败路径须判空 |
| digital-human | 合成 `rig_render.c`（两处取像素） | 设备固件 | 中 | const 入口经访问器取像素（去 const 传可变缓存记账） |
| digital-human | 接管 `digital_human.cc` EnsureLoaded | 设备固件 | 中 | 按空闲 PSRAM 动态调预算 |
| digital-human | host 测试 pack/streamed/v3/render | 测试 | 中 | load 后先 materialize/取像再断言；损坏断言改首次取像 |

## 3. 未知项与假设
- U-1 原文未定义：真机 8MB 是否确实容纳——假设：压缩常驻（≈1.15MB）+ 工作集预算（≤3MB）+ 画布（2×0.5MB）+ 结构余量 < 8MB 扣除其它常驻后的可用；影响：AC-83；验证方式：真机接管复核（本环境不可达、不伪造 PASS）。
- U-2 原文未定义：懒展开是否破坏跨端一致——假设：复用同一 inflate → 展开逐字节等价 → golden 不退化；影响：AC-84；验证方式：host `test_digital_human_render_consistency`。
- U-3 原文未定义：装载期不 inflate 是否放松损坏校验——假设：整包 CRC 仍覆盖 blob，损坏在 CRC 开启时于装载期拦截；仅 CRC 关闭时直达首次取像暴露；影响：`test_rig_pack_v3` 断言口径；验证方式：host 断言首次取像返回 NULL。
