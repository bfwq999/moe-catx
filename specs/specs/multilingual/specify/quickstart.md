# quickstart.md — multilingual 公共·可运行端到端验证

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./quickstart.md` 平移；历史看 git。）

> 各 AC/TP 的执行命令与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令）。
> **重要（诚实纪律）**：截至 2026-10-20 本组件**无任何落地实现**，下列命令均为**落地后应执行的判据**，**本轮未运行**（迁移任务禁止执行构建/测试）。运行级一律记 `SKIPPED`，不判 FAIL、不伪造 PASS（constitution §4）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`。

## 0. 现状核实（只读，已执行）

以下只读扫描证实「未落地」（迁移对齐轮 grep/read 结果，非构建/运行）：

```bash
cd xiaozhi-esp32-embedded2
find main -iname 'language.json' -o -iname '*.ogg' -type f            # 现：空
find main -path '*locale*' -type f                                    # 现：空（无加载器目录）
grep -rIn "locale::\|GetString\|GetPrompt\|EmbeddedResource" main      # 现：无多语言命中
grep -rIn "language" main/ota/ota_service.cc                           # 现：空（OTA 不解析 language）
grep -rIn "GetStr(\"language\"\|SetStr(\"language\"" main              # 现：空（NVS 无 language 读写）
grep -rIn "PlaySound" components/framework/device/codec.h main         # 现：空（Codec 无 PlaySound）
grep -rIn '"Booting\.\.\."' main/application.cc                         # 现：命中（启动屏硬编码，未替换）
```

## 1. 结构断言组（静态扫描类 AC 判据；符号真源见 xiaozhi-esp32-embedded2-api.md / data-model.md）· 落地后执行

```bash
cd xiaozhi-esp32-embedded2
# AC-1/AC-3（语言下发解析 + 白名单 + 合法才写存储；落点 main/ota/ota_service.cc）：
grep -nE 'language|zh-CN|en-US|SetStr\("language"' main/ota/ota_service.cc main/locale/locale.cc
# AC-2（启动早期读语言 + 初始化加载器）：
grep -nE 'GetStr\("language"|locale::Init|kDefaultLanguage' main/application.cc
# AC-4/AC-5（资源随固件进 littlefs）：
ls main/assets/locales/zh-CN/language.json main/assets/locales/en-US/language.json
ls main/assets/locales/zh-CN/boot.ogg main/assets/locales/en-US/boot.ogg
# AC-6/AC-9（加载器三入口 + 回退分支 + 访问前判存在）：
grep -nE 'locale::Init|GetString|GetPrompt|Exists' main/locale/locale.cc include/*/locale.h
# AC-7（屏显取文案，裸字面须为空）：
grep -nE 'GetString\("BOOTING"' main/application.cc
grep -rnE 'DrawTextCentered\("Booting\.\.\."' main/application.cc      # 须为空（已替换）
# AC-8（Codec 播放扩展 + 调用点）：
grep -nE 'virtual void PlaySound' components/framework/device/codec.h
grep -nE 'GetCodec|PlaySound|GetPrompt\("boot"' main/application.cc
# AC-10（分层红线，须为空）：
grep -rIn 'include "app_events\|include "application' components/framework   # 空（框架不引主工程头）
grep -rIn 'cjson\|nlohmann\|json\.hpp' main/locale                            # 空（加载器不引 JSON 库）
```

- 判定口径：断言以 grep 命中计数与「须为空」扫描为准；控制流类（回退次序、存在判定、缺失不写）以代码审查双锚，不接受人工目视关键词。

## 2. 构建 + 资产打包主闸（AC-4/5/10 / TP-2）· 落地后执行

```bash
cd xiaozhi-esp32-embedded2 && idf.py build          # 期望退出码 0，产出 build/embedded2.bin 与 assets littlefs 镜像（locales/ 子目录已烤入）
# 1.75C 有效判定：备份 sdkconfig → 删除 → XIAOZHI_BOARD=waveshare_amoled_175c idf.py build → 验后恢复默认 QEMU
```

- 资源随固件打包能力依赖 **asset-build**（`specs/specs/asset-build/`，已迁入五件套）：`main/assets/locales/<lang>/` 是否被烤进 `/assets` 镜像、分区容量校验，判据以 asset-build 组件为准，本处仅确认多语言子目录进入 `main/assets` 源。

## 3. QEMU 行为验证（条件项：AC-1/2/3/7/8/9 / TP-3）· 落地后执行 · 本轮 SKIPPED

**环境前提**：
- 空闲 QEMU 实例，端口**避开用户占用 5555/5557，用 5595/5597**（embedded2 AGENTS 端口纪律 5590–5599）。
- 「OTA 下发语言」场景依赖**服务端 OTA 响应携带 `language` 字段**（现不下发，见 xiaozhi-esp32-server-api.md）——该场景须待 OTA 侧 `language` 下发落地后方可跑；否则可用手动 `nvs` 写入 `language=en-US` 模拟启动读取。

期望观察：
```
空存储启动（默认 zh-CN）→ 启动屏显示「正在初始化...」而非 "Booting..."
手动 nvs language=en-US 重启 → 启动屏显示 "Booting..."
下发白名单外（如 ja-JP）→ NVS 不变、显示不变
删 en-US 资源文件后启动 → 不崩、回退字面默认/静默跳过
进入运行态 → 日志出现播放 boot 提示音意图（QEMU 默认空实现记日志）
```

- 不可达判定：环境不满足（端口被占 / 实例卡 boot 无输出 / 服务端不下发 language）时记 `SKIPPED(env)` 于 `.loop-state.json`，不判 FAIL、不伪造 PASS。**本组件截至 2026-10-20 全部运行级判据 `SKIPPED(no-impl)`。**

## 4. 宿主机测试

当前无 host 用例（组件未落地）。落地后建议：文案轻量解析抽零依赖纯逻辑走 host ctest（对齐 constitution「纯逻辑优先 host 编译」），列入 tasks 未闭环候选。

## 变更记录

- 20261020_multilingual 迁移新建：判据自旧 `design.md` 测试计划 TP-1~3 与 `spec.md`「验证手段口径」迁入；打包模型按 asset-build 现管线（littlefs，非 `EMBED_FILES`）改写；`"hello world"` 判据据实去除；**§0 只读现状核实已执行（grep/find 证实未落地），§1~§4 为落地后判据、本轮未运行**。

## 工程约束（自 spec.md「工程约束（构建/验证纪律）」迁入，20261028_specs-rewrite）

- **分层与依赖方向**：加载器落应用层；框架/板级不引主工程头、不引 JSON 运行时库；音频播放能力经框架设备接口以默认空实现扩展（embedded2 AGENTS + constitution §3 红线）。绑 AC-10。
- **非目标（范围边界）**：语音对话语种（ASR/TTS/LLM 语言）、服务端按语言选音色/提示词、编译期 Kconfig 语言选项、多于两种语言、资源热更新/OTA 下发语言包（本次仅「选哪种语言」经 OTA，且此项亦未落地）、其它 spec 内显示文案的迁移（本组件只改应用既有启动屏硬编码）。
- 变更记录：20261020_multilingual 新增（原范围章节 + 工程约束，2026-09-19 定调）
