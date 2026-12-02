# data-model.md — digital-human 公共·数据模型（结构契约现状）

> 跨子工程共享一套结构口径：主题描述、资源包格式、运行期槽位/NVS、设备消息、服务端目录。本文件是**结构契约**（不手抄数值）；数值唯一真理在主题源 `theme.json` 与出厂 `emote.bin`。本组件无 SQL 表，故以"结构实体"为单位承载（每个实体末尾带变更记录，无迁移需求时显式标 N/A 并给理由）。
>
> 对应 spec：F-1（主题对象种类）/ F-2（表情与动态）/ F-5（包源形态）/ F-7（双槽与加载）/ F-8（更新下发）/ F-10（显示通路）/ 工程约束（通用化命名）。

## 1. 主题描述（theme.json v3，rig/v3）

设备端 rig 与开发机预览消费**同一份** theme.json（REQ-24.3）。顶层对象种类（F-1 全覆盖）：

| 节点 | 内容 | 说明 | 来源 |
| --- | --- | --- | --- |
| `meta` | `engine`(固定 `rig/v3`) / `version`(3) / `theme_id` / `logic_size[2]` / 面板信息 / `generated_by` | 版本与引擎标识，不匹配即拒绝加载（旧格式/版本拒绝口径归 F-5） | F-5 |
| `parameters[]` | 命名参数：`name` / `neutral` / `min` / `max` / `discrete`(bool) / `derived`(op+inputs) | 离散参数不补间、到时直接取值；派生参数按 op 计算 | F-1/F-2 |
| `parts[]` | 部件：`name` / 类型（image / frames / mask / group）/ `parent` / `z` / `locked` | 父子继承世界变换与累计透明度；同 z 按声明序 | F-1 |
| `bindings[]` | 参数 → 部件属性：`tx/ty/rot/sx/sy/alpha/frame/shape` | 同属性多绑定合成规则：tx/ty/rot 相加、sx/sy/alpha 相乘、frame 取最后、shape 按序插值 | F-1 |
| `expressions[]` | 表情形象：`name` / 档位（多档，约定 `H` 为最强档）/ `parameters` / `timing{in_ms,hold_ms,out_ms,group_offset_ms}` / `motions` | 数量与名字集合由主题声明（F-2 语义由本表承接）；形象是设备实际播放的动画资源 | F-2 |
| `cards[]` | 表情卡（给 LLM 的菜单项，F-17 定稿新增）：`symbol`（LLM 输出的表情符号，主题内唯一）/ `name`（语义名）/ `desc`（使用场景描述，进提示词）/ `expr`（指向的形象名，须在本主题 `expressions` 内）/ `standard`（所属标准表情，可缺省→符号兜底→中性） | 卡与形象**多对一**（多张卡可指向同一形象；一一对应即卡=形象）；合法性与注入口径见 §8 | F-17 |
| `motions[]` | 关键帧动作 | 表情补间后叠加 | F-2 |
| `drivers[]` | pulse / sequence / audio 三类 | sequence：按 `hold_ms` 推进序列值（通用，可用于非音频动画）；audio：绝对 RMS **连续映射开合度**——`rms_min/rms_max` 区间 → 参数 `[min,max]`（开合度 ∝ 能量），包络 `attack_ms`/`release_ms` 平滑；保留 `bands` 作兼容回退（未声明 rms 区间时按离散档选值） | F-2/F-6 |
| `commands[]` | 设备事件 → 表情/动作/驱动器 | 目标缺失即加载期报错 | F-1/F-3 |

**遮罩（mask）部件**：按列描述 `top/bot` 上下沿；`clip` 部件先画进该遮罩离屏图层再按形状多边形裁剪贴上；`follow` 部件逐列按遮罩当前边相对基准形状的位移绘制；所有列 `bot-top<=0.3` 判「闭上」整体不合成；边缘 ±`feather` 线性羽化。

**locked 约束**：`locked` 部件及其子孙只允许 `alpha`/`frame` 绑定，其余加载期判非法（F-1：声明了不支持的能力须明确报错，不得静默画错）。

**变更记录**：`20261019_rig-engine` 主题描述由 v3 承载全部对象种类（替代旧 manifest 平行数组）；`20261018_dynamic-expression-count` 表情数量与名字集合改由主题声明（N=1~24，上限 24）；`20261116_standard-emotion-set`（DM-CHA-05/06/07）主题描述新增 `cards[]`（表情卡：符号 / 语义名 / 描述 / 指向形象 / 标准表情；卡与形象多对一）。无需数据迁移（换主题即换包，结构版本由 `meta` 自描述）。

## 2. 单文件资源包（XZRG v3，emote.bin）

```
[HDR 64B][theme.json 原文][entries N*32B][name pool][blob: 每素材独立 zlib 流（紧凑 3B/px = RGB565 LE16 + A8）]
```

- **HDR**：magic `XZRG` / version `3` / flags(bit0=CRC32) / crc32（覆盖 JSON+entries+pool+blob 四段顺序拼接；blob 为压缩数据）/ json_off,json_size / entry_off,entry_count / pool_off,pool_size / blob_off,blob_size / reserved[4]=0。小端。
- **Entry（32B）**：name_off(相对 pool)/name_len / data_off(相对 blob)/size / w/h / format(1=RGB565LE16+A8 紧凑 + zlib；非 1 拒绝) / reserved[11]=0。约束：`size` = 该素材 zlib 流压缩后字节数（`≤ w*h*4`，否则判非法）；`[data_off,size)` 落在 blob 内、互不重叠、4B 对齐；**name 集合与 theme.json 引用图片集合完全一致**（引用不到/多余素材 → 打包失败，F-5）。展开尺寸 = `w*h*4`（由 w/h 推导，不落盘）。
- **紧凑像素格式（RGB565+A8，3B/px）**：每像素 = `RGB565(小端 2B) + A8(1B)`；RGB565 小端布局为 `[低字节 R4..R0 G2..G0][高字节 G5..G3 B4..B0]`（与框架 `rgb565_t` / `lcd_color_rgb565` 同口径），展开回 RGBA8888：R8=(R5<<3)|(R5>>2)、G8=(G6<<2)|(G6>>4)、B8=(B5<<3)|(B5>>2)、A8 直取；alpha 保真、RGB 为 565 精度（相对源 888 的低位差来自 565 量化本身，视觉无损）。
- **压缩粒度**：每素材独立 zlib 流（每个 entry 一个 stream，单独可 inflate）；加载按 entry **保留压缩字节流常驻、渲染取用时才独立 inflate 到展开缓冲**（懒展开，20261102_dh-lazy-pixel；单素材峰值 = w*h*4，不引入整包连续块依赖，承 F-7/AC-70）。
- **设计要点**：JSON 段保持原文（设备端与预览同源，F-11）；像素 565+A8 紧凑存储 + zlib 压缩、设备端解压展开回 RGBA8888 后合成（合成内核零改动，F-5）；旧 `DHPK` 与旧 `XZRG v2`（version=2 / format=0）包以 `RIG_ERR_MAGIC` / `RIG_ERR_VERSION` / `RIG_ERR_FORMAT` 明确拒绝（旧格式拒绝口径归 F-5）。
- **加载**：整包（或接管缓冲）读入 PSRAM 优先缓冲，JSON 段零拷贝引用；**像素装载期不展开**——每素材只保留其压缩字节流常驻（流式模式独立缓冲、内存模式指针落在 pack_buf 内），渲染合成经 `rig_image_pixels(t,idx)` 按需 inflate 回 RGBA8888、按预算 LRU 缓存/淘汰（分散持有 + 懒展开，F-7/AC-70/AC-83）；运行时结构 PSRAM 动态分配，卸载全量释放。

**变更记录**：`20261102_dh-lazy-pixel` 像素持有由「装载期全量 inflate 展开常驻」改为「压缩字节流常驻 + 渲染按需 inflate + 预算内 LRU 淘汰」（**包格式/Entry/blob 零变更**，仅运行期持有结构与取用路径变）；新增 `RigTheme.comp_bufs/comp_sizes/comp_borrowed`（压缩常驻）、`pix_bufs` 语义改为已展开缓存（装载后全 NULL）、`pix_cached_bytes/pix_cache_budget/pix_stamp/pix_clock`（LRU）。旧：`20261019_rig-engine` 容器格式由旧 dhpack 换代为 XZRG v2 单文件包（免解码 RGBA 平铺）；旧格式加载路径废弃（归 F-5 包格式属主）。`20261028_dh-pack-shrink` 包格式换代为 XZRG v3（RGB565+A8 紧凑 3B/px + 每素材独立 zlib 流；version 2→3、format 0→1；不再向后兼容旧 XZRG v2 包，加载期明确拒绝）。无需数据迁移（旧包在加载期明确拒绝，由更新闭环重新下发新包）。DEC-19~23 已于 2026-10-28 由用户拍板全部采纳推荐（ESP-IDF 内置 zlib / 每素材独立 zlib 流 / VERSION=3·format=1 / RGB565 小端+A8 / level 9）。**DEC-19 实现期更正（2026-10-28）**：ESP-IDF 并无内置 `zlib` 组件，推荐所据事实有误；实际落点为 `esp_rom` 内置 **ROM tinfl**（`tinfl_decompress_mem_to_mem` + `TINFL_FLAG_PARSE_ZLIB_HEADER` 直接解压标准 zlib 流、含 adler32 校验，esp32/esp32s3 ROM 均导出）——零额外 flash、无自研、不移植 miniz 源码，与 DEC-19「复用平台内置解压设施」意图一致；**包格式不变**（blob 内仍是标准 zlib 流，`zlib.compress` 直接兼容），host 侧测试继续用标准 zlib。

## 3. 运行期槽位与持久化（设备侧）

| 项 | 值 | 来源 |
| --- | --- | --- |
| 运行期路径 | `/assets/xiaozhi/<0|1>/emote.bin` | F-7 |
| assets 源目录 | `main/assets/xiaozhi/0/emote.bin`（出厂活动槽）+ `1/KEEP.md`（备份槽占位，运行期零 mkdir） | F-7 |
| NVS | namespace `nvs`，key `xiaozhi_slot`（int32；无记录/非法值 → 归一 0） | F-7 |
| 备份槽 | `active ^ 1`；更新只写备份槽（tmp → 原子 rename → 翻 NVS） | F-7/F-8 |
| 更新状态机 | `idle → downloading → verifying → committing → done`；任一步失败 → `failed` 且不改活动槽 | F-8 |
| 回滚 | 启动：活动槽 →（不可用：文件缺失/结构非法/校验失败）备份槽 + 持久化回滚结果；双失败 → degraded（不崩不断他功能） | F-7 |

**变更记录**：`20261018_asset-restructure-rename` 目录与 NVS 键由 `dh_theme*` 通用化为 `xiaozhi*`（三处一致）；`20261015_theme-assets-slots` 备份槽改出厂镜像预置（运行期零 mkdir）；`20261019_rig-engine` 分区扩容以容纳 5.06MiB 包。无需数据迁移（NVS 键改名在加载期做归一兜底，旧键不读取；出厂镜像随固件重烧）。

## 4. 设备消息契约（WS 下行，xiaozhi 协议透传）

| type | 载荷 | 语义 | 来源 |
| --- | --- | --- | --- |
| `emote` | `{"type":"emote","emotion":"<标准表情语义名>"}` | 主动表情语义切换（机器契约：清单外语义忽略不兜底；主题未映射该语义时按降级口径处理，见 F-17） | F-3/F-17 |
| `llm` | 文本消息带 `emotion` 字段 | LLM 回复首段提取（画文字保留 + 驱动数字人） | F-3 |
| `xiaozhi` | `{"type":"xiaozhi","url":"<主题包URL>","action":"update"}` | 主题更新下发（action 缺省=update；未知 action 忽略） | F-8 |

字段/类型匹配须容忍服务端 `json.dumps` 空格变体（`json_has_type`/`json_has_kv` 宽容匹配纯函数；联调教训：形状假设须与真实序列化器对齐）。

**变更记录**：`20261018_asset-restructure-rename` 主题更新消息 type 由 `dh_theme` 改为 `xiaozhi`、下载键由 `url` 承载；`20261016_server-push-hot-reload` action 缺省=update、未知 action 忽略。无需数据迁移（消息为运行时透传，旧 type 在解析层忽略）。

## 5. 服务端侧数据

| 项 | 值 | 来源 |
| --- | --- | --- |
| 出厂目录 | `data/xiaozhi/emote.bin`（可选预置，便于直接下发） | F-8 |
| 下载路由 | `GET /xiaozhi/xiaozhi/download/{filename}`（basename only + `.dhpack`→`.bin` 白名单口径，路径穿越防护，404） | F-8 |
| 标准表情清单 | 服务端持有的固定语义集合（缺省 6 档，每档一个心情权重，见 §9；跨仓唯一真源在资源工具链共享数据目录，server pytest 直读守护）；**仅用于心情值计算** | F-17 |
| 下发载荷 | 当前主题的表情形象名（服务端按「LLM 符号 → 主题卡 → 形象」解析，见 §8；设备侧硬编码就近映射表退役、`EMOJI_MAP` 下发语义退役） | F-3/F-17 |
| 主题仓库索引 | `data/xiaozhi/index.json`——`themes[]` 每项含 `id`（主题标识）/ `name`（展示名）/ `file`（资源文件名，位于主题根目录下）/ `cover`（封面相对路径）/ `expressions`（本主题包包含的表情对象数组，每项 `{id, name, icon, icon_url}`——id 为表情标识、name 为显示名、icon 为预览图相对路径（数据契约）、icon_url 为按 §1.7 asset 路由拼好的绝对地址（与 cover/cover_url 同款约定，20261106 SP-CHA-28），见本段末登记）/ `status`（`factory` 出厂自带 / `free` 免费下载 / `coming_soon` 即将上线）/ `member_only`（是否会员专属布尔）；清单与封面**只认登记项**，未登记的资源文件不出现在清单；本段末「主题包登记」说明集合来源口径（不含样例数字）。以下字段**待 CHK-1~4 裁决是否落定，裁决前不在 list 接口出参落地**：`download_state`（设备端是否已下载/安装该主题包，现状 F-13 不持久化当前主题，语义未定）、`theme_color`（主题主色，移动端配色随包用）、表情缩略图资源路径（明细页表情预览图来源未定） | F-13（字段扩展 `20261106_dh-expr-pack-ui`） |
| 主题封面 | `data/xiaozhi/covers/<id>.png`（随主题包一起由工具链部署；仅登记路径可读取，越出主题根目录穿越被拒） | F-13 |
| 用户当前应用主题 | **持久化到数据库**（`20261106_dh-expr-pack-ui` 修订 F-13 原「不持久化」取舍，AC-92）：新增自建表 `t_user_theme`——`id`（主键）/ `user_id`（用户 ID，UNIQUE，一用户一条）/ `theme_id`（当前应用主题标识，对应索引 `id`）/ `updated_at` / `download_progress`（INTEGER，0~100；NULL=当前无进行中的下载）；应用成功（§1.8 下发成功）写库、重复应用覆盖更新；下载进度由设备 WS 上行实时写入（AC-93），下载完成/失败清空（置 NULL）。DDL 按工程规范落 `sql/migrations/V<时间戳>__add_user_theme.sql`（SQLite 方言、前向-only、禁改已应用迁移），运行时事实源 `core/user/models.py` 同步，`sql/schema.sql` 快照手工同步 | F-13（修订 `20261106_dh-expr-pack-ui`） |
| 主题下载进度上报 | 设备在主题包下载期间经既有 WS 上行通道周期上报进度消息（`type=xiaozhi_theme_progress`，载荷 `theme_id` + `progress` 0~100；成功发 100、失败发失败终态）：服务端受理后写 `t_user_theme.download_progress`，完成/失败清空；消息类型与载荷为设计契约，不影响设备侧下载→校验→翻槽→热替换闭环（F-8） | F-16（AC-93，`20261106_dh-expr-pack-ui`，CHK-1 裁决） |
| 表情预览图 | 打包工具链生成主题 bin 时**同步生成**每表情静态预览图（`20261106_dh-expr-pack-ui`，CHK-2 裁决）：预览图**不进设备 bin**，随主题部署到服务端主题仓库（主题根目录内），经 §1.7 asset 路由可读，仅供移动端明细页缩略；索引 `expressions[].icon` 登记相对路径 | F-16（AC-94，scripts 份 §1.9） |

> `is_default` 字段语义（`20261106_dh-expr-pack-ui` 起修订，AC-92）：带登录态时解析 `t_user_theme` 中该用户当前应用主题——命中项置顶并返回 `is_default=true`，其余为假；无登录态或无记录时全部为假、顺序与索引登记一致。用于与既有同族主题（表情/时钟/睡眠）的前端消费方式保持一致，避免移动端特判。

**主题包登记（`20261106_dh-expr-pack-ui`，F-16）**：主题包集合与每套表情集合**全部由服务端/主题包实际数据动态提供，本组件不登记、不预设任何具体主题包或表情 ID**（原型稿中的样例主题、样例数字与样例表情 ID 均仅为示意，不构成规格事实）：

- 主题包数量不固定：服务端 `index.json` 登记几项、用户端即见几项（见 server-api §1.6），本组件不预设主题数量。
- 每套主题包的 `expressions[]`（每项 `{id, name}`）由其主题 `theme.json` 声明（F-2），表情数量、ID 与显示名以主题包实际声明为准；不同主题包可声明不同表情集合与数量。
- `status` 语义：factory 常驻默认、不可卸载；free 下载后可应用；coming_soon 可浏览明细但不可切换/应用（移动端按钮禁用，AC-90）。
- 设备侧按主题 `expressions[]` 的 id/名播放（两段式解析，F-3）；移动端透传清单 `expressions` 字段不解释语义。
- 字段定案（CHK-2/3/4 裁决 2026-11-06，见 `checklists.md`）：`expressions` 每项 `{id, name, icon}`——服务端返回显示名与预览图路径；表情预览图由打包工具链生成、**不进设备 bin**；**不加 `theme_color` 字段**（界面配色统一机制层令牌、不随包）。CHK-1 见上表与 AC-92/AC-93。

索引形状（结构契约，示意结构非字面模板）：

```
themes[]: { id, name, file, cover }        # file 必须落在主题根目录内，且其后缀须满足既有下载白名单
```

同一索引登记项数量即用户端可见主题数量；出厂主题的资源文件**保持原位**（根目录内的既有文件名），新增主题以独立文件名平铺在同一根目录，避免破坏既有下载路由的 basename 口径。

**变更记录**：`20261018_asset-restructure-rename` 下载路由 `/xiaozhi/dh_theme/download` → `/xiaozhi/xiaozhi/download`、MCP 工具 `update_dh_theme` → `update_xiaozhi`；`20261018_dynamic-expression-count` 映射目标由预设名改为主题表情名（两段式）。无需数据迁移（服务端为文件与代码层，随部署更新）。`20261030_dh-multi-theme` 新增主题仓库索引（`data/xiaozhi/index.json`）、封面目录与「设备当前主题」记录，**主题本体格式（XZRG v3）与既有下载路由、后缀白名单、防穿越语义零变更**，出厂资源文件不迁移、不改名。

## 6. 事件与驱动器契约（语音活动链路：下行口型 + 上行聆听，F-6 承接）

- **事件语义**：`speech_start` / `speech_stop`（一段语音/播报开始/结束）；上行与下行**来源分离、各自独立出口**，不再合流（AC-66/67）。
- **上行源（用户说话 ⇒ 聆听）**：采集侧帧 RMS → VAD 纯逻辑（attack/release 60/120ms、滞回 0.07、最小驻留 120ms）→ 上行语音活动出口（仅跃变回调）。消费：对主题声明的聆听形态参数（`EyeArt_listen` / `IrisArt_listen` / `BrowArt_listen`）设/清手动值（值 1.0 / 清除），**不触碰 `talk` 行为与嘴部参数**（嘴保持当前表情基准）；主题未声明这些参数 ⇒ 静默无效、降级无反应。停止说话（或会话结束/停止采集补发的收尾）⇒ 清除手动值回归当前表情基准。
- **下行源（服务端播报 ⇒ 口型）**：**按实际写入播放通路的逐块音频能量（RMS）**驱动（不再按服务端播报消息、也不再是固定序列）。播放任务每写出一块 PCM 即回调下行音频能量出口（RMS + 块时长）；消费侧经**输出延迟补偿**（约 `kMouthLatencyMs`，补偿 codec/I2S 缓冲排空）延迟后调 `rig_rule_feed_audio`，由主题 `voice` 行为（`audio` 型）把平滑 RMS 连续映射到 `MouthShape` 开合度（能量大→嘴开、静音→闭）；`talk:start`/`talk:stop` 仅作行为 active 窗口的上下沿边界（上升沿发一次 start；**连续若干静音块才发 stop**（去抖 `kDownlinkSilenceStopBlocks`，避免词间短静音打断口型），10s 兜底上限防嘴常开、孤立 start 200ms 未消费过期丢弃）。这样嘴型随真实波形起伏、且与声音在时间上对齐（延迟补偿消除恒定提前量）。
- **V20 承接**：rig 的 `audio` 驱动器（`voice` 行为 + `feedAudio`）承接下行口型，按平滑 RMS **连续**映射 `MouthShape` 开合度（替代原固定序列口型，修复嘴型与声音不同步）；上行聆听走**手动值覆盖**通道（求值顺序：表情补间 → 动作叠加 → pulse → sequence/audio → 手动值 → 限幅），故叠加聆听不改写情绪表情。
- **已知限制**：聆听形态参数名写在应用层常量表（非主题声明驱动），换主题若无同名参数即降级无反应（AC-67 已定义该降级）；后续如需主题声明化，可在主题 `commands` 增 `listen:start/:stop` 行为型命令替代（本轮不做，避免重新打包与部署资源）。

**变更记录**：`20261015_mouth-speech` 仅驱动嘴通道（不再临时接管画面，由 F-4 会话全程接管覆盖）；`20261019_rig-engine` 口型由主题 sequence/audio 驱动器承接，驱动源口径不变；`20261020_listen-on-uplink` 修改——上行由"驱动嘴"改为"驱动聆听形态参数"，下行驱动判据由服务端播报消息改为实际播出音频能量，两向来源分离（对齐实现现状）；`20261025_lipsync-continuous` 下行口型由固定序列（`talk`）改为 `voice`（audio 型）**连续 RMS 开合映射**（rms_min/rms_max → MouthShape [min,max]），并加输出延迟补偿（kMouthLatencyMs）消除嘴相对出声的恒定提前量。无需数据迁移（纯运行时事件，无持久结构）。

## 7. 迁移与回滚

- 本组件**无 SQL/持久结构迁移需求**：主题包与消息为运行时透传、按版本字段自描述；NVS 键改名在加载期归一兜底；出厂镜像随固件重烧。
- 唯一需"回滚"的语义在运行期（F-7/F-8）：主题更新/启动加载失败时回挂原活动槽或降级，不写持久迁移脚本——属运行时状态机（见 §3 更新状态机与回滚行），非数据迁移。
- 旧包格式（DHPK）不兼容即拒绝加载、由更新闭环重新下发新包，不提供旧→新数据转换。


## 8. 主题表情卡（cards，F-17 定稿）

> **给 LLM 的表情菜单，真源在主题包**：主题有什么卡，LLM 就能用什么卡；服务端只负责「读出来 → 注入提示词 → 解析下发」，不维护任何全局卡清单。卡与形象**多对一**。

**结构字段**（`theme.json` 顶层 `cards[]`）：

| 字段 | 含义 | 约束 |
| --- | --- | --- |
| `symbol` | LLM 输出的表情符号 | 非空；**主题内唯一**（重复 → 非法包，AC-105） |
| `name` | 语义名（REPL 别名、日志与索引用） | 非空；建议小写 ASCII |
| `desc` | 使用场景描述（进提示词，LLM 据此挑选） | 非空；缺省 → 判非法包 |
| `expr` | 指向的形象名 | **须在本主题 `expressions` 内**（不存在 → 非法包，AC-105）；多张卡可指向同一形象 |
| `standard` | 所属标准表情（§9） | 可缺省；缺省按符号查服务端兜底映射，仍未知按中性（AC-109）；标注值须在标准表情清单内（清单外 → 非法包） |

**消费链路**：

- 提示词：当前主题卡清单逐项渲染「符号 语义名 — 描述」→ 注入 `agent-base-prompt.txt` 占位符（AC-107）。
- 下发：LLM 符号 → 卡 → `expr` 形象名 → `emote` 下发（设备按主题内形象名直播，AC-108 / AC-110）。
- 心情值：卡 → `standard` → 权重（AC-109）。
- REPL：形象名 ∪ 卡名作为可解析命令（AC-111）。

**部署登记**：主题部署到服务端仓库时，卡清单随 `index.json` 的主题条目登记（`cards[]` 原样登记），供服务端渲染与解析使用（AC-112）。

**变更记录**：`20261116_standard-emotion-set`（DM-CHA-05/06/07）新增本节。无迁移需求（随主题包走；现有主题的卡面数据由 AI 起草、用户审——CHK-4 已裁定）。

## 9. 标准表情（服务端持有，仅心情值计算，F-17 定稿）

> **服务端唯一固定持有的语义集合**：标准表情不进提示词、不决定设备播放什么，唯一用途是给心情值提供权重。**缺省 6 档**（已裁定 CHK-1）；跨仓唯一真源在资源工具链共享数据目录，服务端与工具链读同一份，server pytest 直读守护（AC-106）。

| 标准表情 | 语义 | 心情权重 |
| --- | --- | --- |
| `love` | 爱慕 / 亲密 / 被喜欢 | +4 |
| `joy` | 喜愉 / 俏皮 / 满足 | +3 |
| `surprise` | 惊讶 / 意外 | +1 |
| `calm` | 平静 / 中性 / 困倦 | 0 |
| `sad` | 低落 / 委屈 / 无奈 | -4 |
| `angry` | 生气 / 不满 | -5 |

**规则**：权重为有界整数，区间 `[-5, +4]`；卡 → 标准表情的解析顺序为「卡上 `standard` 标注 > 符号兜底映射 > 中性 0」；存量 23 张卡 → 6 档的符号兜底映射（数据来源：原 `EMOJI_MAP` 符号集）：

| 标准表情 | 覆盖的存量符号（兜底映射） |
| --- | --- |
| `love` | 😍 adoring、😘 kiss、🤤 craving、😳 shy |
| `joy` | 🙂 smile、😆 laughing、😂 tearsjoy、😎 cool、😌 relieved、😉 wink、😜 playful、😏 smirk、🎵 music |
| `surprise` | 😲 surprised、😱 shocked |
| `calm` | 😶 neutral、🤔 thinking、📢 voice、😴 sleepy |
| `sad` | 😔 sad、😭 crying、🙄 eyeroll |
| `angry` | 😠 angry |

心情值计算方（独立需求 `20261116_mood-value-system`）按「本次输出卡 → 标准表情 → 权重」取增量，不感知主题与形象。

**变更记录**：`20261116_standard-emotion-set`（DM-CHA-05/06/07）新增本节。无迁移需求（不落库，已裁定 DEC-4）。
