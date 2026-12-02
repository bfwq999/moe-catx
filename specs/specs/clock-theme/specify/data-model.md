# 数据模型：clock-theme 钟表组件（现状）

本份承载本组件的**全部数据契约**，分两块：

- **§1~§4 设备侧运行时契约**：主题容器二进制格式、容器内 JSON 结构、主题文件在只读资源分区上的存放口径——该范围内无数据库表。
- **§5 服务端 / App 侧数据模型**：主题包（E3）与时钟主题（E1）的库表、索引、引用完整性与文件布局——落在 `xiaozhi-esp32-server` 的数据库与 `data/clock/` 目录（本章为唯一定义处）。

## 0. 顶层硬约束：主题包必须为单一 bin

- **主题包 = 一个 `.bin` 文件**，且**布局与所有图片等资源统一打包进该 bin**，不得把布局 JSON、底板图片、动态/遮罩/补丁中的任何一项拆成资源分区上的独立文件。
- 唯一承载形态为 §1 的 `CLKP` 单文件容器：其 `layout` 条目（JSON）与 `bg/*`（JPEG 底图）、`anim/*`（二进制动态）、`mask/*`、`patch/*` 全部作为同一文件内的条目共存（§1.2），设备侧只对这个 `.bin` 做惰性 seek 读取（§1.2 惰性口径），不加载、不映射整包。
- 资源分区上**只存在这一个文件**：出厂路径 `/assets/clock/clock.bin`，更新临时文件 `/assets/clock/clock.bin.tmp`（§4），无其它布局/图片副产物。
- 该约束是后续所有 AC（尤其 AC-4 容器合法性、AC-11/AC-12 更新原子性）成立的前提；任何打包/装载改动若引入独立资源文件即视为违反本约束。

## 1. 主题容器文件（`CLKP` 单文件容器）

### 1.1 文件整体布局

```text
+---------------------------+
| Header            32 B    |
| Entry[]  n × 32 B         |   n = header.entry_count
| payload ...               |   逐条目按 name 索引，按 4 字节对齐
+---------------------------+
```

**Header（32 字节，全小端）**

| 偏移 | 字段 | 类型 | 含义与口径 | 必填 | 来源 |
| --- | --- | --- | --- | --- | --- |
| 0 | magic | char[4] | 固定 `CLKP`（不含结束符） | 是 | AC-4（容器合法性判据） |
| 4 | version | u16 | 容器版本，当前 `1`；主版本不同视为不兼容 | 是 | AC-4 |
| 6 | flags | u16 | 预留，当前 `0` | 是 | 设计预留 |
| 8 | entry_count | u16 | 条目数，上限 128（须 ≥ 单主题最大条目数：layout 1 + bg 1 + anim 1 + 发光遮罩若干 + 眨眼/热气补丁 ≤2，固定单主题约 10 条；旧值 64 会把出厂默认主题拒收） | 是 | 解析入口 |
| 10 | design_size | u16 | 设计基准边长（正方形），当前导出为 `360` | 是 | AC-1（居中留边计算） |
| 12 | reserved | u8[4] | 置 0（原 `days` 字段已移除：主题与天数/时刻无关，底板恒为单张固定图，不再按星期轮换） | 是 | 对齐 |
| 16 | total_size | u32 | 整个文件的字节数 | 是 | AC-4（截断判据） |
| 20 | total_crc32 | u32 | 对 header 之后全部字节的 CRC32 | 是 | AC-4 / AC-12（损坏判据） |
| 24 | header_crc32 | u32 | 对 header 前 24 字节的 CRC32 | 是 | AC-4 |
| 28 | reserved2 | u32 | 置 0 | 是 | 对齐到 32B |

**Entry（32 字节 × n）**

| 偏移 | 字段 | 类型 | 含义与口径 | 必填 | 来源 |
| --- | --- | --- | --- | --- | --- |
| 0 | name | char[16] | 条目名，UTF-8、以 `\0` 补齐；区分大小写 | 是 | 惰性读取的索引键 |
| 16 | offset | u32 | 载荷相对文件头的偏移（须 4 字节对齐） | 是 | 解析入口 |
| 20 | size | u32 | 载荷字节数 | 是 | 校验与读取边界 |
| 24 | crc32 | u32 | 该载荷的 CRC32 | 是 | AC-12 |
| 28 | reserved | u32 | 置 0 | 是 | 对齐 |

### 1.2 条目清单（本版）

| 条目名 | 载荷形态 | 出现次数 | 用途 | 消费端 |
| --- | --- | --- | --- | --- |
| `layout` | JSON（见 §2） | 1 | 时间区、日期区与星期区的位置字号、渐变取样表与配色 | 文本绘制 |
| `bg` | JPEG baseline | 1 | 固定底图（与星期/时刻无关，恒为同一张），解码为 RGB565 小端 | 背景合成 |
| `anim` | 二进制（见 §3） | 1 | 发光、眨眼、热气三项连续动态描述（不随星期切换，常驻播放） | 动态层合成 |
| `mask/<i>` | 二进制（见 §1.3.1） | 0..N | 发光层的每像素遮罩（elem/光晕各 4bit） | 发光合成 |
| `patch/eyes` | 二进制（见 §1.3.2） | 0..1 | 眨眼眼睑补丁（有眨眼时 1） | 眨眼合成 |
| `patch/steam` | 二进制（见 §1.3.2） | 0..1 | 热气纹理（有热气时 1） | 热气合成 |

> **惰性读取口径（内存预算的核心）**：同一时刻只有固定底图与动态遮罩/补丁在内存中；`bg` 与 `mask/*` 按条目名逐条 seek 读取，不做整包加载、不做内存映射。

### 1.3 二进制子结构

§1.3.1 遮罩（`mask/<i>`）

| 偏移 | 字段 | 类型 | 含义 | 必填 |
| --- | --- | --- | --- | --- |
| 0 | w | u16 | 宽度 | 是 |
| 2 | h | u16 | 高度 | 是 |
| 4 | data | u8[w*h] | 每像素一字节：高 4 位 = 元素本身强度 e，低 4 位 = 外圈柔光强度 h（0..15） | 是 |

§1.3.2 补丁（`patch/eyes`、`patch/steam`）

| 偏移 | 字段 | 类型 | 含义 | 必填 |
| --- | --- | --- | --- | --- |
| 0 | w | u16 | 宽度 | 是 |
| 2 | h | u16 | 高度 | 是 |
| 4 | rgb | u16[w*h] | RGB565 小端像素（RGB565_LE） | 是 |
| 4+2wh | alpha | u8[w*h] | 每像素透明度 0..255 | 是 |

## 2. `layout` 条目结构（JSON）

顶层：

| 键 | 类型 | 含义与口径 | 必填 | 来源 |
| --- | --- | --- | --- | --- |
| version | int | 结构版本，当前 1 | 是 | AC-4 |
| design | int | 设计基准边长，须与 header.design_size 一致，不一致以 header 为准并告警一次 | 是 | AC-1 |
| time | object | 时间文本的绘制盒 | 是 | AC-2, AC-6 |
| time.x / time.y | int | 文本行盒左上角（设计坐标，像素） | 是 | AC-6 |
| time.w / time.h | int | 文本行盒尺寸 | 是 | AC-6 |
| time.size | int | 字号（像素） | 是 | AC-6 |
| time.adv | int | 数字字符步进宽度（像素） | 是 | AC-6 |
| time.adv_colon | int | 冒号字符步进宽度（像素） | 是 | AC-6 |
| time.color | int[3] | 兜底纯色 RGB（0..255），渐变取样表缺失时使用 | 是 | AC-6 |
| date | object | 日期文本绘制盒，键集合同 `time`（含 date.adv_colon，斜杠复用冒号窄步进） | 是 | AC-6 |
| weekday | object | 星期文本的绘制盒，键集合同 `time`（含 weekday.adv） | 是 | AC-2 |
| tint | object | 时间文本的渐变取样区与其配色 | 是 | AC-6 |
| tint.x0/y0/x1/y1 | int | 取样区矩形（设计坐标），缺任一键即视为无渐变，退回 time.color | 是 | AC-6 |
| tint.grid | int[4][6][3] | 渐变取样表：4 行 × 6 列，每点为 RGB（0..255）；绘制时在表上双线性插值 | 是 | AC-6 |

> 主题与天数/时刻无关：布局不再按星期分日，时间/日期/星期三者均为同一布局对象下的独立文本盒；星期由系统本地星期推导后作为文本层绘制（见 `spec.md` F-1「钟面呈现」），底图本身不烤星期字。

> **坐标系口径**：所有坐标均为「设计坐标」，单位是设计基准（当前 360）下的像素；面板边长不等于基准时，整体居中平移（偏移量 = (面板边长 − 基准) / 2 向下取整），**不做缩放**。

## 3. `anim` 条目结构（二进制）

> 实现定稿时改为二进制：设备侧零依赖解析（不引入 JSON 组件），且能逐字段 memcpy 读取、
> 不受结构体对齐差异影响；打包工具（`tools/pack_clock_theme.py`）是唯一生产者。

全小端，顺序排列：

| 段 | 字段 | 类型 | 含义与口径 | 必填 |
| --- | --- | --- | --- | --- |
| 头 | glow_count | u16 | 发光层数量（0 = 当日无发光） | 是 |
| 每段 | x / y / w / h | u16 ×4 | 遮罩在画布上的位置与尺寸（设计坐标） | 是 |
| 每段 | color | u8 ×3 | 叠加色 RGB | 是 |
| 每段 | pad | u8 | 置 0，对齐到 4 字节 | 是 |
| 每段 | period / phase / lo / hi | f32 ×4 | 呼吸周期（秒）、相位（弧度）、最暗与最亮强度（0..1） | 是 |
| 每段 | mask_name | char[16] | 遮罩条目名（如 `mask/0`） | 是 |
| 眨眼 | has_eyes | u8 | 0 = 当日不眨眼 | 是 |
| 眨眼 | x / y / w / h | u16 ×4 | 放置位置与尺寸（有则出现） | 条件 |
| 眨眼 | kind | u8 | 1 = 常态睁眼、周期性短暂闭合；0 = 常态闭合、周期性短暂睁开 | 条件 |
| 眨眼 | pad | u8 ×3 | 置 0 | 条件 |
| 眨眼 | period | f32 | 眨眼周期（秒） | 条件 |
| 眨眼 | patch_name | char[16] | 补丁条目名 | 条件 |
| 热气 | has_steam | u8 | 0 = 无热气 | 是 |
| 热气 | x / y / w / h | u16 ×4 | 放置位置与尺寸（有则出现） | 条件 |
| 热气 | patch_name | char[16] | 补丁条目名 | 条件 |

> 三类之外的动态（多帧摆动、地面植物随风）本版不实现：参考实现对应项本就为空（`SWAY`/`WAVE` 均为空字典），条目缺失即按静态处理，见 `spec.md` AC-10。
> 热气纹理：参考工程未随仓提供 `art/anim/steam.png`，本版打包产物一律 `has_steam = 0`；条目格式已预留，素材齐备后无需改设备端。

## 4. 主题来源与存放口径

### 4.1 两级主题来源

| 层级 | 来源 | 取值 / 形态 | 选用顺序与口径 |
| --- | --- | --- | --- |
| 1（引导兜底） | 内置默认主题 | 随固件编译进 rodata 的 CLKP 容器字节数组 | **始终可用**，不依赖资源分区；用于首次启动、尚无任何服务端主题时保证有画面（AC-18）；外部文件不可用（缺失 / 损坏 / 版本不符 / 布局缺失）时也回落到它（AC-4） |
| 2（常用） | 服务端今日主题 | `/assets/clock/clock.bin` | 存在且合法则优先装载；**每次服务端拉取成功即覆盖写入此路径并立即替换呈现**——服务端主题优先级高于内置默认主题，内置主题不得反客为主（AC-16 / F-2） |

- 内置默认主题的内容即一个合法 CLKP 容器（格式同 §1），只是来源为固件 rodata 而非文件系统；设备侧对两者走同一套解析路径。
- **出厂内置默认主题文件**：出厂镜像随 `main/assets/clock/clock.bin` 预置一份「内置默认主题」的 CLKP 字节（由 `clock_default_theme.cc` 的 rodata 经 `make_clock_assets/gen_default_clock_bin.py` 提取生成，视觉与层级 1 完全一致）；首次启动即有外部主题、省去 fallback 视觉跳变，服务端主题仍按 §4.1 层级 2 优先级更高、可覆盖（AC-16 / F-2 不变）。目录仍须被镜像收录——资源分区属 littlefs、运行期不得新建目录，而更新写入需要该目录已存在（`KEEP.md` 仅作生成说明占位，非运行时消费文件）。
- **主题包不是设备侧格式**：服务端 / App 侧的「主题包」（`spec.md` E3，含星期/节假日/默认三类时钟主题）是服务端概念，设备永远只收到按优先级解析出的**一个**时钟主题（一个 CLKP 容器）；设备侧不做星期与节假日判断，容器格式不因之改变。主题包的数据契约（库表 / 文件布局 / 解析规则）见 §5。

### 4.2 只读资源分区上的文件口径

| 项 | 取值 | 口径 |
| --- | --- | --- |
| 外部主题路径 | `/assets/clock/clock.bin` | 出厂预置「内置默认主题」字节 + 运行期服务端更新覆盖写同一路径；每次装载只读此正式路径；出厂内置与服务端更新共用此路径，服务端主题优先级更高（AC-16 / F-2） |
| 出厂主题文件内容 | 内置默认主题 CLKP 字节 | 由 `clock_default_theme.cc` 的 rodata 经 `make_clock_assets/gen_default_clock_bin.py` 提取生成，视觉等同层级 1（§4.1）；可被服务端主题覆盖；rodata 兜底仍保留（外部损坏时 fallback，DEC-19 / DEC-22） |
| 下载临时文件 | `/assets/clock/clock.bin.tmp` | 下载完成后改名覆盖；中途残留不影响正常装载 |
| 备份槽 | 无 | 单件覆盖，不留双份；更新失败保持已装载内容（改名覆盖是原子的）；新包不可用则回落内置默认主题 |
| 大小上限 | 1 MiB | 外部更新包由下载侧拦限，超出即判失败并保持现状（AC-12）；内置默认主题同受此预算约束，并计入固件体积核算 |
| 目录说明占位 | `main/assets/clock/KEEP.md` | 说明 `clock.bin` 的生成方式与目录收录约定（更新写入依赖目录先存在）；非运行时消费文件；20261028 收敛轮曾删除烘焙的 `clock.bin` 仅留占位，2026-10-29 决策恢复出厂内置（见 §4.1 / DEC-22） |

## 5. 主题包（E3）数据模型（服务端 / App 侧）

> 本章是主题包的**唯一定义处**；`xiaozhi-server-api.md` §1.3 与 `mobile-api.md` §3 只引用本章、不复制字段。设备侧不消费本章任何结构——设备永远只收到解析后的**一个 E1**（§1 的 CLKP 容器）。

### 5.1 两级实体与选择/下载单位

| 实体 | 定义 | 承载 | 消费端 |
| --- | --- | --- | --- |
| E1 时钟主题 | 单个 CLKP 容器及其元数据 | 文件 `clock.bin`（§1） + `t_clock_themes` 一行 | 设备：`update_clock_theme` → 下载该 `clock.bin` |
| E3 主题包 | 一组时钟主题的集合（星期 / 节假日 / 默认三类槽位） | `data/clock/index.json` 的 `packages[]` / `clocks[]`（不落地为数据库表，见 §5.3） | 服务端：今日主题解析；App：用户的选择单位 |

- **选择单位是包、下载单位是主题**（DEC-18）：用户在 App 选包，服务端按 §5.6 解析出当日该用的一个主题，设备只下载那一个容器；二者由服务端衔接，设备侧零感知。
- **主题包不是文件格式**：不存在"包文件"，包只是库表中的一组映射；包体仍是各自独立的 `clock.bin`，§0「单 bin 容器 + 单件原子替换」的硬约束不被破坏。
- 主题包与设备侧无关的部分（节假日日历来源、运营录入界面）不在本组件范围内，本章只定**数据契约**。

### 5.2 存储分工与文件布局

> 〔20261108 裁定 · `DM-CHA-01`〕**主题包元数据（`packages[]` 含 `package_type`）以 `data/clock/index.json` 为运行期唯一真源**，与现有 server runtime 的 `_load_index()` / `_legacy_items()` 兜底口径一致；**不引入 `t_clock_package_themes` 表**，20261028 规划的库表化方案整体按本裁定回归索引文件真源（库表不再作为运行期存储）。

| 内容 | 落点 | 口径 |
| --- | --- | --- |
| 包 / 主题的元数据、槽内映射（含 `package_type`） | `data/clock/index.json`（`packages[]` / `clocks[]`） | **运行期唯一真源**；server 解析与 `/clock/list` 均从此读取；运营改包改此文件（单一真源，无双写漂移） |
| 容器字节与封面图片 | `xiaozhi-esp32-server/data/clock/<theme_id>/clock.bin`（+ 封面文件） | 只读托管，文件名即主题 id；下载路由按 id 直出 |
| 服务端数据库（`t_clock_packages` / `t_clock_themes` / `t_clock_package_themes`） | 〔不采用 · 20261108 裁定〕 | 20261028 规划的库表方案按本裁定**不落地为运行期存储**；如历史已有迁移/模型，标记废弃、运行期不依赖 |

### 5.3 主题包 / 主题字段契约（承载于 `data/clock/index.json`，不落地为数据库表）〔20261108 裁定〕

> 〔20261108 裁定 · `DM-CHA-01`〕本节字段均以 `data/clock/index.json` 的 `packages[]` / `clocks[]` 为承载，**不以数据库表形式存在**；`t_clock_package_themes` 不引入，20261028 规划的库表化方案整体回归索引文件真源（见 §5.2）。下表按"字段契约"列示，落点统指索引文件键。

> 命名遵循 `xiaozhi-esp32-server/AGENTS.md`：表名 `t_` 前缀、小写下划线；字段名避开 MySQL 保留字/关键字，不依赖反引号转义（仅作历史命名参考，不落地）。

#### 5.3.1 时钟主题字段（承载于 `data/clock/index.json` 的 `clocks[]`，不落地为表）〔20261108 裁定〕

| 字段（index.json `clocks[]` 键） | 类型 | 含义·口径 | 必填 | 来源与回写 / 落点 |
| --- | --- | --- | --- | --- |
| id | VARCHAR(64)，主键 | 主题标识；与包体目录名 `data/clock/<id>/` 同名；即下载 / 预览路由中的 `{clock_id}` | 是 | 导入脚本写入；`core/api/clock_handler.py` 读 |
| name | VARCHAR(128) | 展示名（App 列表文案） | 是 | 运营录入 / 导入 |
| cover | VARCHAR(255)，可空 | 封面相对路径，拼 `${API_BASE_URL}/xiaozhi/clock/asset/{id}/{cover}` | 否 | 导入；`handle_list` 返回 `ClockItem.cover` |
| bin_path | VARCHAR(255) | 容器文件相对 `data/` 的路径，默认 `clock/<id>/clock.bin` | 是 | 导入写入；`handle_download` 读 |
| size_bytes | INTEGER，可空 | 容器字节数；用于 1 MiB 预算校验与下载进度总长 | 否 | 导入时 stat 回填 |
| enabled | BOOLEAN，默认 1 | 停用后不出现在清单、不参与今日解析 | 是 | 运营 |
| created_at | DATETIME，默认 now() | 创建时间 | 是 | DB |
| updated_at | DATETIME，默认 now()、更新时刷新 | 更新时间 | 是 | DB |

> 变更记录：20261028_clock-theme-package-datamodel 新增（`data/clock/index.json` 的 `clocks[]` 迁入此表；需迁移）。

#### 5.3.2 主题包字段（承载于 `data/clock/index.json` 的 `packages[]`，不落地为数据库表）〔20261108 裁定〕

| 字段（index.json `packages[]` 键） | 类型 | 含义·口径 | 必填 | 来源与回写 / 落点 |
| --- | --- | --- | --- | --- |
| id | VARCHAR(64) | 包标识；App 选择单位，即 `/xiaozhi/clock/update/{id}` 的 id | 是 | 运营录入 / 索引登记 |
| name | VARCHAR(128) | 包名（App 列表文案） | 是 | 运营录入 |
| cover | VARCHAR(255)，可空 | 包封面相对路径，拼 `.../xiaozhi/clock/asset/{package_id}/{cover}` | 否 | 运营录入 |
| default_theme_id | VARCHAR(64) | 兜底主题，三级优先级的最低一级；引用 `clocks[]` 中某主题 id | 是 | 运营录入；§5.6 第 3 级读取 |
| enabled | BOOLEAN，默认 1 | 停用后不出现在清单、不参与解析 | 是 | 运营 |
| package_type | VARCHAR(16)，默认 `'normal'` | **主题包类型**：`normal`=普通（恒取默认主题，对应「手动固定一款表盘」）／`week`=星期（按星期槽位解析，对应「按星期自动切换」）；供 §5.6 分支与 `/clock/list` 输出 | 是 | 运营录入 / 索引登记；`DM-CHA-01` 新增，承载于 `data/clock/index.json`（不新增 DB 列、不引入 `t_clock_package_themes`） |
| created_at / updated_at | DATETIME | 同 §5.3.1 | — | 索引登记（可选） |

> 变更记录：20261028_clock-theme-package-datamodel 原规划迁入 `t_clock_packages` 表（需迁移）；**〔20261108 裁定〕按 `DM-CHA-01` 回归索引文件真源，本字段不再落地为表**。
> `DM-CHA-01`（20261102_moecat-expr-watch，状态 `pending-impl-sync`，batchId `20261102_moecat-expr-watch-b1`）：主题包类型（`package_type`）承载于 `data/clock/index.json` 的 `packages[]`，**不新增 `t_clock_package_themes` 表、不新增 DB 列**；`/clock/list` 响应每项携带 `package_type`，旧客户端忽略即可。受影响 AC-20, AC-21, AC-22。

#### 5.3.3 包内主题与槽位映射（承载于 `data/clock/index.json` 的 `packages[].weekdays` / 节假日内嵌，不落地为表）〔20261108 裁定 · 不引入 `t_clock_package_themes`〕

> 〔20261108 裁定 · `DM-CHA-01`〕原 20261028 规划的 `t_clock_package_themes` 表**不引入**；包内槽位映射（星期 / 节假日）承载于 `data/clock/index.json` 的 `packages[]` 内嵌结构（见 `packages-registry.md` 的 `cat-week-7d.weekdays` 等），不再独立成表。下方为字段契约参考（键名对应索引文件内嵌字段）：

| 字段（index.json 内嵌键） | 类型 | 含义·口径 | 必填 | 来源与回写 / 落点 |
| --- | --- | --- | --- | --- |
| package_id | VARCHAR(64) | 所属包（即 `packages[]` 的 `id`） | 是 | 索引登记 |
| theme_id | VARCHAR(64) | 被引用的时钟主题（`clocks[]` 的 id） | 是 | 索引登记；§5.6 命中后取其容器生成下载地址 |
| slot_type | VARCHAR(16) | 槽位类型，取值 `weekday` / `holiday`；**默认主题不落本结构**（落在包 `default_theme_id`） | 是 | 索引登记 |
| weekday | INTEGER，可空 | 1..7（1=周一 … 7=周日）；`slot_type='weekday'` 时必填 | 条件 | 索引登记；§5.6 第 2 级读取 |
| month_day | VARCHAR(5)，可空 | 节假日月日，格式 `MM-DD`（如 `10-01`）；`slot_type='holiday'` 时必填 | 条件 | 索引登记；§5.6 第 1 级读取 |
| holiday_year | INTEGER，可空 | NULL = 每年重复生效；有值 = 仅该年生效 | 否 | 索引登记；§5.6 第 1 级裁决 |
| sort_order | INTEGER，默认 0 | 同日多条命中时的裁决序 | 是 | 索引登记 |

> 变更记录：20261028_clock-theme-package-datamodel 原规划为独立表（`t_clock_package_themes`）；**〔20261108 裁定〕按 `DM-CHA-01` 不引入此表，槽位映射回归 `data/clock/index.json` 内嵌结构**。

#### 5.3.4 `t_devices`（既有表）— 新增列，需要迁移

| 列 | 类型 | 含义·口径 | 必填 | 来源与回写 / 落点 |
| --- | --- | --- | --- | --- |
| current_clock_package_id | VARCHAR(64)，可空，索引 | 该设备当前绑定的主题包（用户选择结果）；今日主题解析的输入 | 否 | App 下发成功时由 `clock_handler.handle_update` 回写；未选包时为 NULL |
| timezone_offset | INTEGER，可空，默认 480，范围 [-86400, 86400] | 设备时区偏移（**分钟，东为正**；480 = UTC+8）；钟面按此分解本地时间；缺省 480 对齐 OTA `timezone_offset=8` | 否 | 移动端「时区设置」经 `POST /xiaozhi/timezone` 保存时由 `timezone_handler` 回写；设备 `self.device.set_timezone` 下发 + 上线补发依据（F-3 / AC-30~AC-33） |

- **既有列 `current_clock_id` 语义收窄**：仍存在，但只表示「最近一次实际下发成功的那个时钟主题 id」，用于 `/xiaozhi/clock/list` 的 `is_default` 标记与置顶；**不再承载"用户选的是谁"**（该职责归 `current_clock_package_id`）。
- 绑定粒度为**设备级**：同一用户的多台设备各自记一行，解析时用「用户 → 默认设备 → 该设备的包」（与 `xiaozhi-server-api.md` §1.4 一致）。

> 变更记录：20261028_clock-theme-package-datamodel 新增列（`ALTER TABLE ... ADD COLUMN`，可空、无需回填）；需迁移。`20261114_device-timezone` 增量新增 `timezone_offset` 列（设备级时区偏移，分钟东为正，默认 480，CHECK 范围 [-86400, 86400]）：需新增前向-only 迁移 `sql/migrations/V<yyyymmddHHMMSS>__add_devices_timezone_offset.sql`（`ALTER TABLE t_devices ADD COLUMN timezone_offset INTEGER NOT NULL DEFAULT 480 CHECK(timezone_offset BETWEEN -86400 AND 86400)`），并同步 `sql/schema.sql` 快照与 ORM `core/user/models.py`（运行时事实源）；该列承载 F-3 服务端存储与 MCP 下发/上线补发。

### 5.4 索引、约束与引用完整性（〔不采用 · 20261108 裁定〕随真源回归 `data/clock/index.json` 不落地为库表）

> 〔20261108 裁定 · `DM-CHA-01`〕主题包真源回归索引文件后，本节的库表级主键 / 索引 / 唯一约束 / 外键**不再落地**；索引文件内嵌结构的等价一致性（如包内 weekday 唯一、引用主题存在且启用）由 server 解析层（`resolve_today_theme` 改用索引口径，§5.6）运行时校验，等价沿用下列规则原文。

| 对象 | 定义 | 口径 |
| --- | --- | --- |
| 主键 | 三张新表各按 §5.3 定义 | — |
| 索引 | `ix_clock_themes_enabled(id, enabled)`、`ix_clock_packages_enabled(id, enabled)`、`ix_pkg_themes_package(package_id)`、`ix_pkg_themes_theme(theme_id)`、`ix_devices_clock_package(current_clock_package_id)` | 清单查询与解析按 id / 包查，绑定列按设备查 |
| 唯一约束 | `uq_pkg_slot_weekday(package_id, slot_type, weekday)` | 每包每个星期至多一个主题；`holiday` 行 `weekday` 恒 NULL，而 NULL 在 SQLite / MySQL 唯一索引中互不冲突，故同一包可有多条节假日行 |
| 外键 | 〔不采用 · 20261108 裁定〕索引口径下等价外键（包引用主题存在且启用、默认主题指向有效主题）由 server 解析层运行时校验（§5.6），不落地为库表外键 | 逻辑约束由应用层校验 |

引用完整性规则：

1. 包引用的 `theme_id` 必须存在于 `t_clock_themes` 且 `enabled=1`；引用了停用/缺失主题的行在解析时**视为未命中**，按 §5.6 继续降级到下一级。
2. 主题被任一包引用时**不得物理删除**，先解除映射；下线主题走 `enabled=0`。
3. 包被设备绑定时不得直接删除；删除前须先将 `t_devices.current_clock_package_id` 置 NULL（否则按拒绝删除处理）。
4. `default_theme_id` 指向的主题须存在且启用；否则该包视为「无可用主题」，解析返回错误码（AC-17 保持当前主题）。

### 5.5 对外路由的 id 语义（下发侧与下载侧不是同一个 id）

| 路由 | id 语义 | 口径 |
| --- | --- | --- |
| `GET /xiaozhi/clock/list` | **包 id** | 返回主题包清单（用户选择单位）；`is_default` 由设备的 `current_clock_package_id` 判定并置顶 |
| `GET /xiaozhi/clock/update/{id}` | **包 id** | 服务端按 §5.6 解析出今日主题后，向设备下发该主题的下载地址 |
| `GET /xiaozhi/clock/today` | 无 id | 设备日更入口；按设备绑定包解析，返回今日主题的下载地址与主题 id |
| `GET /xiaozhi/clock/download/{clock_id}` | **主题 id**（传包 id 时按 §5.6 解析出今日主题兜底） | 设备下载的是单个 CLKP 容器，与 §1 格式无关地保持一致；**响应体必须就是该容器文件的字节**（判据见下方 §5.5.1）[← 20261102_clock-download-clkp] |
| `GET /xiaozhi/clock/download/{clock_id}/{filename}` | **主题 id** + 包目录内文件名 | 返回包目录内具体文件（`manifest.json` / 封面等，防穿越）；仅供展示资源与**老固件**（已废弃只读）的 manifest→bundle 链路消费，**新设备侧不解析 manifest**（§5.7）[← 20261102_clock-download-clkp] |
| `GET /xiaozhi/clock/asset/{clock_id}/{rel}` | **主题 id**（包封面用包 id） | 封面预览；路径形态不变 |

> 契约变更：`update/{id}` 的入参由「主题 id」改为「包 id」（DEC-18 的必然推论），路径形态与移动端 `pushClock(id, token)` 调用不变，仅服务端解析语义变化。

#### 5.5.1 `download/{clock_id}`（无 `filename`）的容器定位判据 [← 20261102_clock-download-clkp]

> 背景：真机日志暴露该路由在无 `filename` 段时返回的是包目录的 `manifest.json`（566 字节 JSON），而设备侧 `ClockUpdater` 只认 §1 的 `CLKP` 容器，必判「整包校验失败」并保持当前主题（设备行为正确，服务端契约违约）。本小节把“路由响应体 = 容器字节”升为可验判据。

1. **定位顺序**（命中即止）：
   1. 把 `clock_id` 当**主题 id** 查 `t_clock_themes.bin_path`（库表为运行时事实源，§5.2）→ 容器 = `<cwd>/data/<bin_path>`；
   2. 库表未命中（无行）→ 把 `clock_id` 当**包 id** 按 §5.6 解析出今日主题，回到步骤 1（使 `/list` 里包条目的 `url` 可直接下载）；
   3. 库不可用（无库 / 查询异常）或未解析出主题 → 退回文件口径：`index.json` 定位主题目录 + 该目录 `manifest.json` 的 `bg.path`（缺省 `clock.bin`），保持既有部署可用。
2. **响应体判据**：返回文件前 4 字节必为 `CLKP`，且总长与索引登记的 `size_bytes`（或文件实际大小）一致（索引口径）。
3. **失败语义**：定位完成但容器文件不存在 → `404` 并写明“容器缺失”；**绝不回退返回 `manifest.json`**（回退即复现本缺陷：设备只会报「整包校验失败」，而下发侧任务已落 `failed`，运维无处查因）。
4. **下发侧一致性**：`handle_update`（包口径与旧清单口径两分支）、`handle_today` 与 `/list` 各 `url` 字段均指本路由的无 `filename` 形态，不得再拼 `/manifest.json`（旧清单分支原先就拼这个，对重构固件同样必失败）。

### 5.6 今日主题解析规则（服务端，判定权归服务端）

> 覆盖 AC-16 / AC-17；设备只取回结果，不在本地做星期与节假日判断（DEC-16 / DEC-18）。

> 〔20261108 裁定 · `DM-CHA-01`〕**解析数据源为 `data/clock/index.json` 的 `packages[]` 内嵌槽位**（`weekdays` / 节假日内嵌），不读库表；`resolve_today_theme` 须改用索引口径（见 `core/utils/clock_package.py`，当前仍连 `session`，属 ③ IMPLEMENT 待回退项）。

输入：设备绑定的 `current_clock_package_id`；日期 `date`（设备本地日期，缺省按服务端当日）。
**先按包类型分支**（`DM-CHA-01`，覆盖 AC-20 / AC-21）：

- `package_type='normal'`（普通包）：**直接进入第 3 级默认**，恒返回 `default_theme_id`，任何日期结果相同；不读取星期 / 节假日槽位。
- `package_type='week'`（星期包）：按下表**自上而下命中即止**；存量行默认 `normal`，故旧包行为不变。

自上而下**命中即止**：

1. **节假日**：取 `slot_type='holiday'` 且 `month_day` = 当日 `MM-DD` 且（`holiday_year IS NULL` 或 `holiday_year` = 当年）的行；多条命中时**有具体年份者优先**，其次 `sort_order` 升序、再其次 `id` 升序，取第一条。仅 `week` 包参与（优先级仍高于星期）。
2. **星期**：取 `slot_type='weekday'` 且 `weekday` = 当日 ISO 星期（1=周一 … 7=周日）的行。仅 `week` 包参与。
3. **默认**：取包表 `default_theme_id`（`normal` 包的唯一出口）。
4. **均不命中**（未绑定包 / 包停用 / 主题停用或缺失）→ 返回明确错误码，设备侧按 AC-17 **保持当前主题不变、仅记一次失败**，不黑屏、不空白。

命中后：返回该主题的下载地址（`/xiaozhi/clock/download/{theme_id}`）与主题 id；**下发成功后**回写 `t_devices.current_clock_id`（供 list 置顶）。解析本身不写库。

### 5.7 与设备侧的关系（边界）

- 本章任何结构都不进入设备：设备收到的仍是 §1 的单文件容器，下载与校验口径（§4.2）不变。
- 包内主题数量无硬上限；单主题容器体积仍受 §4.2 的 1 MiB 预算约束，导入时由 `size_bytes` 记录、下载侧拦限。

## 6. 迁移与回滚

### 5.7 服务端代码落点（20261028 收敛轮落地）

> 〔20261108 裁定 · `DM-CHA-01`〕本节所列 20261028 库表化代码（`models.py` 三模型 + `Device.current_clock_package_id`、`resolve_today_theme` 连 `session`、`clock_import` 落库、`clock_handler` 包口径优先）为**历史落地项**；按本裁定主题包真源回归 `data/clock/index.json` 后，这些须由 ③ IMPLEMENT **回退为读索引文件**（解析层改索引口径、`_package_items` 改读 index.json 或删除、落库导入废弃）。本轮仅文档定稿，不改代码与迁移文件。

| 文件 | 角色 | 口径 |
| --- | --- | --- |
| `sql/migrations/V20261028143000__add_clock_theme_package.sql` | 演进事实源 | 前向-only；建三表 + `t_devices.current_clock_package_id` + 五索引/一唯一约束 |
| `core/user/models.py` | 运行时事实源 | 新增 `ClockTheme` / `ClockPackage` / `ClockPackageTheme` 三个模型与 `Device.current_clock_package_id` |
| `sql/schema.sql` | 最终态快照 | 与迁移链手工保持同步 |
| `core/utils/clock_package.py` | 今日主题解析 | `resolve_today_theme`（三级优先级、命中即止、不写库）、`download_url`、`delete_theme`（引用完整性）、`disable_theme` |
| `core/utils/clock_import.py` | 一次性导入 | `import_from_index`（整体成功/失败、`size_bytes` 回填、`bin_path` 与 CLKP 合法性校验）、`validate_clkp_file`、`seed_fixture`（结构化落库入口） |
| `core/api/clock_handler.py` | HTTP 路由 | 新增 `handle_today`（`/xiaozhi/clock/today`）；`handle_list` / `handle_update` 先走包口径、库内无包时退回旧 `index.json` 口径（DEV-8） |
| `core/http_server.py` | 路由登记 | `/xiaozhi/clock/today`（GET + OPTIONS） |
| `tests/test_clock_package_resolve.py` | 用例 | UT-45 / UT-47 / UT-48 / IT-11 |
| `tests/test_clock_package_import.py` | 用例 | UT-46 / UT-47 / IT-10 + 迁移可应用与 ORM/SQL 字段一致性 |

### 6.1 服务端库表迁移（本组件首份库表）〔20261108 裁定：运行期真源回归后本节为历史落地项，待 ③ IMPLEMENT 评估回退〕

- 迁移脚本：**`xiaozhi-esp32-server/sql/migrations/V20261028143000__add_clock_theme_package.sql`**（SQLite 方言，前向-only，版本号取创建时间戳；20261028 收敛轮落地）——一次建三张表 + `t_devices` 新增列；执行由既有 `core/db_migrate.py` 在启动 `init_db` 时应用，也可 `python -m core.db_migrate` 手动触发。
- 同步三处（强制）：新增脚本的同时须改 `core/user/models.py`（ORM 运行时事实源：新增 `ClockTheme` / `ClockPackage` / `ClockPackageTheme` 模型与 `Device.current_clock_package_id`）与 `sql/schema.sql`（最终态快照，手工同步）。
- **初始数据导入（一次性）〔20261028 已落地，待 ③ IMPLEMENT 回退〕**：从既有 `data/clock/index.json` 导入 `clocks[]` → `t_clock_themes`、`packages[]` → `t_clock_packages` + `t_clock_package_themes`（按 20261108 裁定，此项落库流程后续废弃，`index.json` 直接为运行期真源）；`packages[]` 不存在时**只导入主题、不臆造包**（包的星期/节假日映射属运营数据，无信息可推导），此时设备未绑定包 → 日更按 §5.6 第 4 项返回错误码、设备保持当前主题。
- 导入后 `index.json` 不再被运行期读取（§5.2）；既有 `t_devices.current_clock_id` 保留原值，不回填 `current_clock_package_id`。

### 6.2 容器换代与回滚

- 主题容器换代：旧格式（EAF 容器）随本次换代整体失效，不做兼容读取；设备遇到 magic 非 `CLKP` 的文件按容器损坏处理，**改用内置默认主题呈现**（AC-4）。
- 设备侧回滚方式：重新下发一个可用包覆盖外部路径即可回到该版本；删除或置空外部文件则回落到内置默认主题。运行期不做自动回滚。
- 服务端库表回滚〔不采用 · 20261108 裁定〕：20261028 库表化方案按 `DM-CHA-01` 回归索引文件真源后，本回滚流程不再适用；若需清理历史库表，属 ③ IMPLEMENT 评估项。包体文件在 `data/clock/` 独立存在，删表不丢文件（如需重新导入按 §6.1）。
