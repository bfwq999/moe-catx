# 确认区（CHK 澄清 + DEC 决策）：digital-human（描述驱动的通用部件树数字人引擎）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。本组件当前无待答项：历史 CHK/DEC 已全部闭环并回写 `specify/` 各设计份，逐条留痕如下（非待办）；过程看 git 与 `specs/changes/<需求ID>/`。

> **测试追溯指针**：本文件的 `UT-n` 由 `./spec.md` 的 AC 派生（测试名带 AC 号、本份不立清单）；跨单元耦合测试（IP/IT）见 `./integration-test.md`（原 `plan/unittest.md` 已归位并按 IP/IT 重写为纯集成测试设计，原 U-n/UT-n/TP-n 清单不再保留）。

（历史澄清与决策汇总如下——自原 `spec/checklists.md` 与 `plan/checklist.md` 合并迁入，条目原文保留、仅路径引用同步；20261028_dh-pack-shrink 的 DEC-19~23（用户拍板「全部采纳推荐」，含 DEC-19 实现期 esp_rom tinfl 事实更正）原 checklist 未及收录，记录见 `specs/changes/20261028_dh-pack-shrink/` 与 `../review/appendix_20261028_dh-pack-shrink_report.md`。）

## 20261106_dh-expr-pack-ui 表情主题包并入（已闭环 · 2026-11-06 用户逐条拍板，答复已回写 specify/ 各设计份）

> 本增量把 Moe-Cat 设计稿「表情主题包」作为 digital-human 的数字人主题包用户端预览与选择界面（F-16 / AC-86~94）。

### CHK（需求澄清 · 已采纳）

- **CHK-1 下载进度 / 已安装状态**：〔用户拍板：做下载中进度〕① 当前用户选择（应用）的主题持久化落库——新增自建表 `t_user_theme`（用户维度、一用户一条），应用成功写库、清单带登录态回显 `is_default`（AC-92）；② 下载进度真实跟踪——设备在主题包下载期间经 WS 上行周期上报（`xiaozhi_theme_progress`），服务端写 `t_user_theme.download_progress`（0~100，终态清空），清单返回（AC-93）。（已回写 `data-model.md` §5 / `server-api.md` §1.6/§1.8/§1.9 / `embedded2-api.md` §1.3.x）
- **CHK-2 表情缩略图来源**：〔用户拍板：缩略图来自主题包内含表情预览图——由 scripts 打包工具链在生成 bin 时同步生成预览图，预览图**不进设备 bin**，随主题部署到服务端仓库，仅供移动端预览〕（已回写 `xiaozhi-esp32-scripts-api.md` §1.9 / `data-model.md` §5 / `server-api.md` §1.6/§1.7 / `spec.md` AC-94）
- **CHK-3 表情显示名**：〔用户拍板：由服务端返回显示名〕清单 `expressions` 定为对象数组，每项 `{id, name, icon}`（已回写 `data-model.md` §5 / `server-api.md` §1.6 / `mobile-ui.md` §3/§4）
- **CHK-4 主题配色**：〔用户拍板：不需要主题色〕不加 `theme_color` 字段；移动端界面配色统一取机制层令牌、不随包（已回写 `mobile-ui.md` §3）

### DEC（设计决策）

（无新增 DEC——四条 CHK 答复即定案，无需另行决策。）

## 历史闭环汇总（自原 spec/checklists.md 迁入）


> **测试追溯指针**：本文件的 `UT-n` 由 `./spec.md` 的 AC 派生（测试名带 AC 号、本份不立清单）；跨单元耦合测试（IP/IT）见 `./integration-test.md`（原 `plan/unittest.md` 已归位并按 IP/IT 重写为纯集成测试设计，原 U-n/UT-n/TP-n 清单不再保留）。

> 本文件为规格澄清确认区，按需求 ID 分节；需求澄清闭环后写进 `specify/` 并删除对应分节。
> 组件当前状态：review（V20 主轮 VERIFY PASS 待 converge、V20.5 增量已判 done，feature 整体随主轮收口），澄清分节应已闭环删除。

## 20261019_spec-restructure 结构迁移（重建占位）

- 状态：本文件在聚合根五件套结构迁移（去领域层、平铺于 `specs/specs/digital-human/`）清理 `embedded2` 残留目录时，随 `embedded2/digital-human/checklists.md` 一并被删；因 digital-human 全程未跟踪 git、且本组件已 review/done（澄清分节应已闭环），此处重建为最小框架。
- 说明：如原 `checklists.md` 含未闭环的澄清分节，请从个人/会话备份恢复；重建版不引入任何需求口径变化。

## 20261020_listen-on-uplink 上行驱动聆听 / 下行驱动口型（已闭环）

- 状态：已闭环（2026-10-20 全部 5 条 CHK 采纳推荐并回写清单，CHK 条目已删除）
- 采纳结论与回写位置：
  - 主题未声明聆听参数 ⇒ 降级无反应（不报错、不判非法包）→ `./spec.md` AC-67
  - 聆听期间新情绪到达 ⇒ 情绪切换先落、聆听叠加保留、停说回归切换后情绪 → AC-67
  - 上行聆听复用既有语音活动判定的阈值与跃变（不引入第二套参数）→ F-6 正文
  - 数字人未呈现态仍判定但无可见反应、不报错 → F-6 正文 + AC-67
  - AC-20 删除"上下行并发"旧判据，上行口径归 AC-66 → AC-20（已就地改写）
- 对应验收点：`./spec.md` AC-66（上行不驱动嘴）、AC-67（上行驱动聆听呈现、保留情绪）；跨单元耦合断言见 `./integration-test.md` IT-5（IP-5 上行/下行语音活动）。

## 历史决策索引（已回写，分节仅存痕；自原 plan/checklist.md 迁入）


> 本文件是 ③ PLAN 阶段的决策确认区：本需求技术决策/选型逐条 + AI 推荐，**答完回写设计后闭环删除本节**。当前无未闭环 DEC——历史决策已全部回写 `plan/` 与 `data-model.md`，索引如下（留痕，非待办）。

## 历史决策索引（已回写，分节仅存痕）

### 20261012_theme-pack（确认单 #1~#4，用户拍板）
- DEC-1 加载路径：选 B——`.dhpack` 从 littlefs 分区加载（非 OTA 远程下发）。（已回写 data-model §3；V20 起包格式换代为 XZRG，路径契约不变）
- DEC-2 `speech.session` 改外部事件驱动（消除"话说完嘴还在动"）。（已回写 data-model §6）
- DEC-3 `parameters.dimensions` 改紧凑平行数组（cJSON 开销可控）。（已回写 data-model §1；V20 起 manifest 即主题源 theme.json 原文）
- DEC-4 嘴区脏矩形 `layout.mouth.region` = MRX/MRY/MRW/MRH = 145/212/69/56，脚本直读同源抽取。（已回写 data-model §1；V20 起几何由主题描述声明）

### 20261015_mouth-speech（用户拍板）
- DEC-5 口型沿用二值开合循环，不接通 `voice_lipsync` 幅度连续驱动。（已回写 data-model §6；rig audio 驱动器为绝对 RMS 选档，仍二值）

### 20261015_session-full-takeover（用户拍板升级）
- DEC-6 接管范围升级为会话全程接管（kAiChatting 也接管）。（已回写 embedded2-api §2/§5；后被 20261016 开关回落 + 20261018 归属门控修订，代码路径保留）

### 20261016_auto-enter-off（用户拍板回落）
- DEC-7 `kDigitalHumanAutoEnter=false`（启动进钟表、桌面态不自动接管）。（已回写 embedded2-api §2；spec F-4 变更记录）

### 20261019_rig-engine（用户拍板）
- DEC-8 资源包选「RGBA 位图平铺」换设备端零解码（体积不作为本轮验收项，如实记录）。（已回写 data-model §2）
- DEC-9 引擎换代范围：保留对外接口/映射/口型/双槽热替换/启动链路不回归，替换渲染内核与包格式。（已回写 plan.md §4 与 embedded2-api §1/§3）

### 20261020_listen-on-uplink（用户拍板：全部采纳推荐）
- DEC-10 上行聆听的驱动方式：选 **B——应用层用手动值覆盖驱动主题聆听形态参数**（`EyeArt_listen` / `IrisArt_listen` / `BrowArt_listen` 置 1.0、停止清除）。否决候选 A（复用主题既有 `listen` 命令：其映射为 `expression→LISTENING`，会整脸切表情，违反"保留当前情绪"）与候选 C（改主题新增 `listen:start/:stop` 行为型命令：需重新打包并部署 emote.bin，本轮不划算）。（已回写 embedded2-api §1.1、data-model §6）
- DEC-11 两向语音活动出口形态：选**两个独立出口**（上行 / 下行），不用"单一出口 + 来源参数"——调用点语义自明、便于静态断言与单测。（已回写 xiaozhi-service 组件 `specify/xiaozhi-esp32-embedded2-api.md` §1.21）
- DEC-12 聆听跃变**不引入插值状态机**（起止瞬变），沿用既有 VAD 判定阈值与"会话结束/停止采集补发停止"收尾。（已回写 data-model §6）
- 已知限制（如实记录）：聆听形态参数名写在应用层常量表、非主题声明驱动，换主题若无同名参数即降级无聆听反应（AC-67 已定义该降级）；后续如需主题声明化，可在主题 `commands` 增行为型 `listen:start/:stop` 替代。

### 设计优化：渲染性能与送显（用户拍板：采纳子矩形推送 + 首帧清底 + 帧预算收紧）

- DEC-13 送显优化主方案：选 **A——框架 `DisplayDevice` 新增 `FlushFrameRect(x1,y1,x2,y2)` 原语（默认退化整屏 FlushFrame）+ 数字人每帧仅推舞台子矩形**。否决候选 B（直接改 QEMU 后端内部分块、不暴露原语给框架：破坏 F-10「应用层走框架原语」纪律、且其它消费者无法复用）。送显数据量 466²→360² 约降 40%，直接缩短 `esp_lcd_qemu_rgb` 的 `draw_bitmap` 自旋忙等（「送显在途超 300ms」根因）。
- DEC-14 清底优化：选 **A——仅接管首帧整屏 `Clear` 铺边框，之后每帧全屏 `Clear` 调用为 0**。依据：舞台含中性底图完全不透明、每帧整块覆盖中心，边框不随帧变化；否决候选 B（每帧继续整屏 Clear：纯浪费 868KB/帧 memset）。首帧清底由 `need_clear_` 标志（接管边沿置位）控制。
- DEC-15 帧预算：选 **A——100ms 收紧到 40ms（~25fps）**。依据：音频任务优先级(8)高于渲染 Loop(3)，提速不被饿死；放宽到 40ms 既让嘴型顺滑、又不争抢时钟皮肤引擎(prio 2，接管时前台已暂停)。否决候选 B（保持 100ms：≈10fps 嘴型仍卡）。
- 已知限制（如实记录）：① 真机 GC9B72 后端仍为已知限制（返回 NULL 降级），其 `FlushFrameRect` 走默认整屏退化，行为不变；② 无图形消费者环境（headless QEMU）仍走 300ms 降级（AC-65 不退化，属预期）。

### 增量脏矩形渲染（性能优化，用户拍板：①静止跳过 + ②脏区送显 + ③局部重绘 一次做完）

- DEC-16 888 累积缓冲 acc **持久化**：由 `RigScratch` 持有（懒按 dst 尺寸分配、跨帧复用），取代每帧 `rig_alloc+memset` 整幅（360×360×4≈518KB/帧）；增量帧只清/合成/量化脏区。（已回写 `rig/rig_render.{h,c}`）
- DEC-17 脏区口径：**相邻帧部件世界矩阵 / alpha / 遮罩形状发生变化**的部件，其本帧∪上帧屏幕包围盒并集 = clip；首帧 / 接管（`need_clear_`）/ `clear` 时退化为整画布。否决候选「参数→固定区域映射」：参数与屏幕区域是主题相关的，通用引擎无法预设，故按部件实际位移计算（主题无关、正确）。
- DEC-18 静止帧跳过 + 脏区送显：外壳比较相邻帧 `values`（全同即静止）→ 跳过合成与送显，只睡帧预算；非静止帧按 clip 做 `BlitStrip` + `FlushFrameRect`（只推脏区）。否决候选「仅送显脏区、不动合成」：合成 CPU（acc+memset+量化全画布）未省，正是用户要优化的③，故否。
- 已知限制：① 真机 GC9B72 后端未实现，其 `FlushFrameRect` 走默认整屏退化（脏区送显在真机暂不生效，待后端落地）；② headless QEMU 无取帧消费者，`draw_bitmap` busy-wait，fps 数字仍测不出（脏区只减数据量、不改变 busy-wait 语义）；③ 增量正确性由新增 host 测试「多帧增量 == 整帧」+ `render_consistency`（整帧不变）双重守护。

## 20261030_dh-multi-theme 数字人多主题与移动端切换（AI 代拍板 · 已闭环，分节删除）

> 用户授权口径（原文）：「你自行设计，中途不要找我确认，直接搞直到 converge 完成」——本需求 SPEC 阶段的 CHK/DEC 由 AI 代拍板并在本节留痕后**分节闭环删除**，不再走人工卡点；下列决策已回写 `spec.md`（F-13 / AC-75~79）、`data-model.md §5`、`xiaozhi-esp32-server-api.md §1.6~§1.8 / §2.2 / §4`、`xiaozhi-esp32-scripts-api.md §1.6~§1.7`、新建 `xiaozhi-esp32-mobile-ui.md`、`integration-test.md`（IP-9/IT-9）。

- **DEC-24 服务端主题怎么组织**：选 **A——既有主题根目录加 `index.json` 索引，出厂资源文件原地不动，新主题以独立文件名平铺同目录**。依据：① 既有下载路由的 basename + 后缀白名单语义（server-api §1.4，稳定性：契约不变）不动 ⇒ 设备侧零改动；② 与 emoji/clock/sleep 同族主题的「索引 + 清单/封面/下发」范式一致，移动端可直接复用既有范式。否决 B（每主题一个子目录 + 下载路由改 `${id}/${file}`）：要改已冻结的下载契约、且设备侧 URL 拼接需同步改，超出本需求范围。
- **DEC-25 第二个主题怎么来**：选 **A——零第三方依赖地程序化生成几何部件 + `theme.json`（robot），走既有 `pack_rig.py` 打包**。依据：本需求目的是验证「多主题共存 + 用户侧切换」链路，不是做美术；程序化生成可入仓、可复现、不引入美术依赖，且天然满足 V20「图片部件 + 单一主题描述」源形态。否决 B（复制 paopao 改配色）：只是同一套美术的第二副本，部件名/参数名/表情名无差异，验证不出「换角色不改代码」之外的多主题差异，且会污染源结构。
- **DEC-26 是否连带更新出厂主题在服务端仓库里的资源文件**：选 **A——按现行工具链重新打包部署为合法 XZRG v3 包（文件名与组织不变，只换代内容）**。依据：`20261028_dh-pack-shrink` 起旧 XZRG v2 包在设备加载期被明确拒绝（AC-73），服务端仓库里的旧格式包会让「切回出厂主题」必然失败——本需求验证的正是切换可行性，不更新则验的是一条注定失败的链路。否决 B（保持旧文件不动）：清单能列、下载能成，但设备加载必拒，验收会变成假通过。
- **DEC-27 移动端落点**：选 **A——在既有「风格」页增「数字人主题」区块**（不新增 Tab/页面）。依据：该页已有「列表 + 选中 + 应用 + 结果提示」整套范式与主题配色，新增区块范围最小且不动导航；新增独占页会重复一套导航与错误处理。否决 B（新增底部 Tab）：`HomeScreen` 的 TABS 与导航结构变更范围更大，且与表情/时钟/睡眠主题的既有组织方式不一致。
- **CHK**：本需求无需求口径歧义，不立澄清项。
- 状态：**已闭环（closed）**，本节自 ./checklists.md 删除，痕迹仅存于 git 与本段的删除说明。

## 本轮（2026-10-19 迁移轮）说明

- 本迁移轮为**规格重组**（旧四分文件 → 新五件套 + changes 台账），无新增技术决策；迁移中形成的两个组织决策记录于此备查：
  - **组织决策 A**：组件平铺于 `specs/specs/digital-human/`（不设领域/分组层级，对齐 `specs-loop-engineering.mdc` §4；数字人另涉及 server/scripts，以 `subprojects` 口径在 changes.md 标注）。
  - **组织决策 B**：验收夹具与验证脚本（旧 `specs/digital-human/artifacts/`）先随组件迁至 `specs/specs/digital-human/artifacts/`，后于 2026-10-19 二次迁至 `xiaozhi-esp32-scripts/make_human_assets/tests/`（归属打包工具工程的测试目录，与 pack_rig/pack_theme 同仓内聚，路径推导 `parents[3]` 深度不变）；它们是 AC 判据的组成部分，须在源处可追溯；不属"运行期临时文件"。

## 20261101_repl-enter-clock REPL human clock 进入钟表应用（已闭环 · 2026-11-01 设计出口签准）

- 状态：已闭环——用户 2026-11-01 答复"是"签准设计；结论已回写 `spec.md` F-14 / `design.md` §7 / `app-manager` F-12 与 design §10；对应任务见 `../tasks/tasks.md` T25-1/T25-2。
- 范围确认：只加 `human clock` 一个 REPL 子命令进入钟表应用，不引入进入其它应用的通用 REPL 命令（防蔓延）。[x] 采纳推荐：范围收紧为单命令。

### CHK（需求澄清 · 已采纳）
- CHK-1 命令名采用 `human clock`——与既有 `human` REPL 命令同前缀、开发期入口统一；该命令虽不驱动数字人，但归在 `human` 解析器下便于开发期记忆与维护。
- CHK-2 非运行态（配网/启动/OTA）下静默忽略（状态机安全忽略，与 `wake` 非运行态口径一致）；REPL 侧回显仍给出"进入钟表"提示（幂等无害），后续如需显式反馈另提。

### DEC（设计决策 · 已采纳）
- DEC-1 经 `kEnterClock` 事件走状态机统一迁移（与 `wake` 路径一致，状态驱动应用生命周期单一入口，不留"直调 `AppManager::StartDefault`"旁路）。
- DEC-2 数字人接管态先 `EnterDigitalHuman("off")` 交还，避免交还与钟表抢写同一帧缓冲、确保钟表真进前台。


## 20261101_task-launcher（任务创建点迁移至框架统一门面 · 无待澄清项）
- 状态：无待澄清项（已对照核查）——本组件既有 2 处任务创建点迁移为经框架统一任务门面创建，任务名/栈值/优先级/绑核/放置域原值平移，行为与对外契约零变更；本组件 F/AC 正文零改动，迁移任务落 `../tasks/tasks.md`（机制本体与设计真源见 `../framework/specify/` F-9）。

## 20261102_dh-lazy-pixel 数字人主题像素按需懒展开（已闭环 · 2026-11-02）

- 背景：数字人接管时 `load fail .../emote.bin(内存不足)` → `ESP_ERR_NO_MEM` → 降级无画面，后接 `esp_task_stack_is_sane_cache_disabled` 断言复位（①接收任务栈回片内已单独修复）。②本需求根因：装载期将 106 素材全量展开为 RGBA8888 常驻（实测 ≈4.87MB）+ 画布 2×≈0.5MB，超 8MB PSRAM 扣除常驻后余量（AC-70 预言的「总量不足」失效）。
- 用户指令：「1+2 都要改、不要问我、都做」——设计枚决内嵌执行、采纳下述推荐，不阻塞等待逐项签准。

### DEC（设计决策 · 采纳推荐）
- DEC-1 机制：像素改「装载期只保留压缩流常驻 + 首次取用 inflate + 预算内 LRU 淘汰」；备选 A（提高 PSRAM 预算/降画布分辨率）、B（不缓存、每帧现取现放）、C（仅底图常驻、其余每帧重解）均被否——A 不改总量根因且伤画质，B/C 逐帧重 inflate 拖垮帧率；采纳懒展开（工作集缓存、只碰 RAM 不读 flash）。
- DEC-2 正确性口径：懒展开复用同一 `inflate_to_rgba8888`，展开结果与「装载即全量展开」逐字节等价 ⇒ 跨端 golden 一致不退化（host ctest 验证）；「能否装进 8MB」属真机 footprint、不伪造 PASS。
- DEC-3 行为契约变更：装载期不再 inflate ⇒ 「压缩损坏」从装载期 `RIG_ERR_IMAGE` 改为首次取像（`rig_image_pixels` 返回 NULL）时暂露；整包 CRC 开启时仍在装载期拦截（仅 CRC 关闭时直达解压）。已同步改 `test_rig_pack_v3` 断言。
- DEC-4 const 传递：`rig_render` 入口 `t` 为 `const RigTheme*`，而 `rig_image_pixels` 需 mutate 缓存记账（`pix_bufs`/`stamp`/`cached_bytes`）——取像处 `(RigTheme*)t` 去 const 传入访问器（缓存属内部可变记账，const 仅约束外部）。
- DEC-5 预算取值：默认 `RIG_PIX_CACHE_BUDGET_DEFAULT`=2MB；固件侧 EnsureLoaded 按实测空闲 PSRAM 动态调（减画布/留 1MB 余量、上限 3MB），host 测试用 `rig_theme_materialize_all` 全量展开不淘汰。
- DEC-6 失败路径守护（实现期发现）：`rig_theme_free` 逐块释放 `comp_bufs[i]`/`pix_bufs[i]` 前必须判指针非空——装载若在像素循环前失败（坏包/截断/格式拒绝），`comp_bufs`/`pix_bufs` 仍为 NULL、`comp_borrowed` 仍为默认 false，旧写法 NULL 解引用崩溃（host ctest 捕获、已修）。

## 20261110_dh-resident-load 数字人主题资源开机长驻装载与轻量交还（用户预授权 · 2026-11-10）

- 用户指令：「SPEC 回流后，无需确认设计，直接进入实现」——CHK/DEC 按条目内 AI 推荐答案裁定留痕，契约随本轮落盘即冻结，直进 ③ IMPLEMENT 连续自主执行段。
- CHK：无需求口径歧义——「启动装载、长住内存、避免唤起慢」口径明确；内存可行性测算已在需求对话完成并留档 `specs/changes/20261110_dh-resident-load/requirement.md`（稳态净增 ≈2.0MB，8MB PSRAM 包络内），不立澄清项。

### DEC（设计决策 · 按用户预授权采纳 AI 推荐）
- **DEC-1 长驻范围**：压缩流 + 结构 + 画布 + 渲染运行时**全量长驻**，交还只清 LRU 展开缓存（`ReleaseVolatile`）。备选「仅常驻压缩流+结构、画布按需」被否：省 0.52MB 但保留交还/接管画布分配窗口与「资源归位前画布分配失败」缺陷类（2026-11-07 复盘），收益小、保留风险。
- **DEC-2 装载时序**：`kBootComplete` → 转投 `kDigitalHumanPreload` 应用事件 → fw_evt（16KB 片内栈）执行 `EnsureLoaded()`；时钟皮肤先行由事件队列顺序保证（kBootComplete 分发中状态机先投 kMainStateChanged 驱动 AppManager 启动钟表）。备选「直接订阅 kBootComplete 同步装载」被否：须落在片内栈任务（关 cache 红线）且事件上下文重活会阻塞分发。
- **DEC-3 失败语义**：预装载失败（水位门禁拒绝/装载失败）仅告警、不阻断启动，回退既有延迟装载；水位门禁沿用 AC-86 双底线常量**不调参**。
- **DEC-4 全量释放路径收口**：渲染任务交还路径由 `ReleaseResources`（全量）改为 `ReleaseVolatile`（轻量）后，`ReleaseResources` 无剩余调用方（装载失败/热替换各有自有清理路径），随本增量移除——防「轻量/全量」双路径漂移。
- 状态：**已闭环（closed）**——用户 2026-11-10 预授权免逐项签准，本节留痕后不再等待答复。


## 20261116_standard-emotion-set 表情卡、标准表情与表情清单动态注入（裁定记录 · 已结清）

> 本分节原承载 CHK/DEC 待答条目；**2026-11-16 用户全部裁定完毕**（三轮口径演进后定稿），全部条目已回写 `specify/` 各设计份并删除原文，本分节转为裁定记录留痕。契约随之冻结，可派生 tasks 进 ③ IMPLEMENT。

### 口径演进（三轮）

1. **F-CHA-05 首版**：标准表情清单（23 项）驱动主题形象、主题挂卡。——被用户否决。
2. **F-CHA-06 二版**：标准表情精简且仅用于心情值；提示词表情清单按主题动态注入；REPL 按实际主题表情。——方向对，但「LLM 菜单=服务端固定卡集」仍不符用户意图。
3. **F-CHA-07 定稿**：**LLM 菜单直接取自主题包**（`cards[]` 一等公民，卡与形象多对一），服务端唯一固定持有**标准表情**（仅心情值）；服务端 23 情绪名（EMOJI_MAP）下发语义退役；设备侧硬编码就近映射表退役。

### 裁定结果（全部「按推荐」，已回写）

| 条目 | 裁定 | 回写位置 |
| --- | --- | --- |
| CHK-1 标准表情集合与数量 | **6 档**：`love +4 / joy +3 / surprise +1 / calm 0 / sad −4 / angry −5`（区间 `[-5,+4]`） | `data-model.md` §9、`design.md` §16 |
| CHK-2 卡与形象的关系 | 卡为一等公民（`cards[]`），**多对一**指向形象；卡=形象即一一对应 | `data-model.md` §8、`spec.md` F-17 |
| CHK-3 卡未标 `standard` 的兜底 | 卡标注 > 符号兜底映射 > 中性 0 | `data-model.md` §8/§9、`server-api.md` §1.5 |
| CHK-4 现有主题卡面数据 | paopao（15）/ robot（6）的卡数据**由 AI 起草、用户审** | `scripts-api.md` §1.10、`design.md` §16 |
| CHK-5 标准表情真源落点 | 跨仓唯一真源放资源工具链共享数据目录，服务端直读守护 | `server-api.md` §1.5、`scripts-api.md` §1.10 |
| DEC-1 提示词注入方式 | 模板占位符 `{{expression_list}}` | `server-api.md` §1.11、`design.md` §16 |
| DEC-2 设备侧硬编码表 | **退役**（`server_emotion_map.h`；`EMOJI_MAP` 下发语义同步退役） | `embedded2-api.md`、`server-api.md` §1.2/§1.5 |
| DEC-3 挂卡承载形式 | 主题描述顶层 `cards[]`（独立列表，非内嵌形象） | `data-model.md` §1/§8 |
| DEC-4 标准表情是否落库 | **不落库**（跨仓数据文件，随部署生效） | `data-model.md` §9 |
| DEC-5 设备当前主题判定 | 设备 WS 上行上报为准 + `t_user_theme` 回退 | `server-api.md` §1.12 |
| DEC-6 REPL 未命中回执 | 回执「当前主题无此表情」并保持当前表情不变 | `embedded2-api.md` REPL 段 |
| （沿用）主题外符号处理 | 忽略：不换表情、不改心情、不报错 | `server-api.md` §1.2、`spec.md` AC-108 |
