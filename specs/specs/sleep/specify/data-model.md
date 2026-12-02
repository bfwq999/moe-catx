# 数据模型：sleep 睡眠模式组件（现状）

> 嵌入式组件，无 SQL 表。数据模型 = 资产资源清单（构建期）+ 运行时状态（非持久化）+ 分区表变更（board_moe）。所有条目末尾带变更记录。

## 1. 资产资源清单（assets 分区 · littlefs · 出厂仅预置双槽占位）

- 载体：`/assets/sleep/`（littlefs，运行期**可写**）；出厂资产镜像只烤入**双槽占位目录** `0/` 与 `1/`（各含 `KEEP.md` 防格式化丢弃），**不烤入任何主题包**（主题包运行期由服务端经下载路由下发后写入对应槽，仿数字人 `emote.bin` 双槽做法）。
- 运行期目录约定：`/assets/sleep/<slot>/`（`slot` ∈ {0,1}），活动槽由 NVS `sleep_slot`（SLEEP-CHA-1 键名） 记录；下载/热替换写入 standby 槽、`rename` 原子替换、NVS 翻槽（见 §4）。
- 主题包格式（服务端托管、设备下载）：服务端投放**单一容器文件** `sleep_<id>.sltp`（单主题单包，容器格式 `SLTP` v1），设备下载后整包校验、解包为 `sleep_<id>.jpg`（JPEG 360×360 底图）+ 可选 `sleep_<id>.fxz`（SFXZ 动画资源）+ 可选 `sleep_<id>.scene.json`（场景定义），落地于备用槽后翻活动槽生效。**容器格式见 §5.1、条目格式见 §5.2、场景定义见 §5.3**。来源：参考工程 `face/sleep/` 同款资源（字节一致），由服务端打包托管，**设备不烤入任何主题资源**。
- 写约束（沿用 littlefs VFS 教训）：运行期**只用 `fopen/fwrite/rename/remove`**，**禁止 `mkdir`**（`mkdir` 会触发 assert 崩溃）；槽目录须出厂镜像预置，不运行时新建。

**出厂预置文件条目（仅占位）**

| 文件 | 格式 | 尺寸 | 用途 |
| --- | --- | --- | --- |
| `sleep/0/KEEP.md` | 文本 | <1 KB | 活动槽占位（防格式化丢弃） |
| `sleep/1/KEEP.md` | 文本 | <1 KB | 备用槽占位 |

> **设备端出厂零主题资源**：两槽内**不得**出现 `sleep_<id>.jpg` / `.fxz` / `.scene.json` / `.sltp` 等主题文件（20261103 用户纠偏回流的执行口径；权威副本在服务端 `data/sleep/`）。

- 音频资源：**无**（CHK-1：音乐都来自服务器流）。
- 容量对拍：出厂睡眠资产 ≈ 2×KEEP.md（KB 级），不再占用 0.77 MB；assets 装载率回落到 ~80%，余量留给运行期下载主题包（单个主题包 jpg+fxz 约 0.1~0.65 MB，双槽并存约 1.3 MB 内）。mkstorageimg 超容即构建失败（显式失败，不静默）。
- 变更记录：
  - 20261021_sleep-mode 新增睡眠资产目录与 12 文件条目（jpeg 底图 6 + SFXZ 动画资源 6；无音频资源）
  - 20261022_sleep-mode 增轮（用户纠偏回流）：出厂**不预制**主题包，仅预置双槽占位目录；主题包改为运行期由服务端下载到 assets 双槽（仿数字人），删除 12 文件烤入口径
  - 20261103 增轮（需求 20261103_sleep-theme-package，用户纠偏回流）：**设备端出厂零主题资源**（执行纠偏：实现轮误把六套主题烤进 `main/assets/sleep/{0,1}`，本轮回退为仅 `KEEP.md` 占位）；权威副本归服务端 `data/sleep/`；主题投放单元改为单文件容器 `.sltp`（见 §5）

## 2. 运行时状态（非持久化 · 内存）

**睡眠会话状态机**（SleepApp 持有；持久化 = 无）

| 状态 | 含义 | 合法迁移 | 触发 |
| --- | --- | --- | --- |
| 未进入 | 默认 | → 表盘呈现中 | 长按 / self.sleep.start / kSleepEnter |
| 表盘呈现中 | 表盘在屏、动画运行 | → 动画暂停（熄屏）/ 未进入（退出） | screen off / 退出路径 |
| 动画暂停 | 熄屏停动画、白屏不推送 | → 表盘呈现中（亮屏） | screen on |

**音乐流播放状态机**（随服务端 music 信令迁移）

| 状态 | 含义 | 合法迁移 | 触发 |
| --- | --- | --- | --- |
| 未播放 | 无音乐流 | → 播放中 | music start + OPUS 帧到达 |
| 播放中 | 解码播放持续 | → 挂起 / 未播放 | 唤醒 duck（清队列）/ music stop |
| 挂起 | duck 期间静默 | → 播放中 | 服务端续泵（对话结束回睡眠态） |

**睡眠定时**：时长 0..1440 分钟（0=不限时）；到点走退出路径（上报 stopped/timeout）；服务端 duration 与本端 timer 命令同域。

- 变更记录：
  - 20261021_sleep-mode 新增两张运行时状态机与睡眠定时口径（原「白噪音播放状态机」随 CHK-1 撤销）

## 3. 分区表变更（board_moe `components/board_moe/partitions.csv`）

> **落位口径**：睡眠资源（主题包）一律落 **assets 分区**（littlefs，运行期可写）——出厂仅预置双槽占位、运行期由服务端下载写入；**OTA 双槽只承载固件镜像，不承载睡眠资源**。下表 OTA 槽缩小是为 assets 分区扩容腾出 Flash 空间（总容量不变），而非承载睡眠资产。

| 分区 | 原 Offset/Size | 新 Offset/Size | 理由 |
| --- | --- | --- | --- |
| ota_0 | 0x20000 / 0x420000 | 0x20000 / 0x300000 | 为 **assets 分区扩容**腾出 Flash 空间（OTA 双槽 4.2 MB→3 MB）；app 现约 1.92 MB，3 MB 槽余 ~0.9 MB（sleep 增量预估 ≤ 0.3 MB） |
| ota_1 | 0x440000 / 0x420000 | 0x320000 / 0x300000 | 同上（OTA 双槽对称缩小） |
| assets | 0x860000 / 0x7A0000 | 0x620000 / 0x9E0000 | **睡眠主题包（运行期下载）落本分区**：出厂内容 7.83 MB → 7.06 MB（不再烤入 0.77 MB 主题包，仅 2×KEEP.md）+ 运行期下载主题包双槽余量 ~1.3 MB → 需 ≥ 8.36 MB；取 10.35 MB 留增长余量 |
| nvs/otadata/phy_init | 不变 | 不变 | — |

- 挂载标签 `assets` 与 base path `/assets` 不变（framework storage 复用）。
- **迁移与回滚**：分区表几何变更不支持 OTA 跨表升级——首次必须 USB 整片烧录（与参考工程 STAGE4 报告同结论）；回滚 = 恢复原 partitions.csv 重新整片烧录。无数据迁移（assets 为**运行期可写**分区，出厂仅预置双槽占位、主题包由运行期下载写入，整片烧录即清空重建；NVS 无跨版本需迁移的既有键）。
- 变更记录：
  - 20261021_sleep-mode 修改 board_moe 分区表几何（ota 双槽 0x420000→0x300000、assets 0x7A0000→0x9E0000；需整片烧录、无数据迁移）
  - 20261022_sleep-mode 二次回流（用户纠偏：资源放 assets）：修正分区变更理由——睡眠资源落 assets 分区（运行期下载写入），OTA 双槽缩小系为 assets 扩容腾位而非承载睡眠资产；assets 出厂内容扣除不再烤入的 0.77 MB 主题包

## 4. NVS 键

- 命名空间：沿用框架统一存储门面（`Storage::nvs()`），键名前缀 `sleep_`；读写经 SleepApp 配置模块，缺省值兜底。

| 键 | 类型 | 默认 | 含义 | 来源 | 流向 |
| --- | --- | --- | --- | --- | --- |
| `sleep_theme` | 字符串 | `rain` | 默认睡眠主题标识 | F-7/AC-1 | 表盘加载（F-1） |
| `sleep_duration` | 整数 | 0 | 默认时长分钟（0=不限时） | F-7/AC-1 | 退出定时（F-5 AC-3） |
| `sleep_backlight` | 整数 | 100 | 默认背光亮度 | F-7/AC-1 | 背光 PWM（F-1/命令） |
| `sleep_autoenter` | 布尔 | false | 自动进入开关 | F-7/AC-2 | 定时进入判定 |
| `sleep_auto_hhmm` | 字符串 | `22:30` | 自动进入时刻（HH:MM） | F-7/AC-2 | 定时进入判定 |
| `sleep_slot` | 整数 | `0` | 主题包活动槽（0/1，双槽热替换） | F-1 AC-10 | 主题包下载/热替换 |

- 迁移：无需数据迁移（新增键，缺失即取默认值）。回滚：删除键即恢复默认行为。
- 键名约束（SLEEP-CHA-1，2026-11-09）：全部 NVS 键 ≤15 字符（ESP-IDF `NVS_KEY_NAME_MAX_SIZE-1`），`sleep_app.cc` / `sleep_themes.h` 以 `static_assert` 编译期防回归。
- 变更记录：
  - 20261021_sleep-mode 核实无 NVS 新增（显式结论）
  - 20261022_sleep-mode 增轮新增 5 个 NVS 配置键（主题/时长/亮度/自动进入开关与时刻；无需迁移，缺失取默认）
  - 2026-11-09（SLEEP-CHA-1）键名防回归改名：`sleep_brightness`→`sleep_backlight`、`sleep_auto_enter`→`sleep_autoenter`、`sleep_theme_slot`→`sleep_slot`——三旧键各 16 字符超 NVS 键名上限 15 字符，真实 NVS 读写必败（`SaveConfig` 不查返回值 ⇒ 亮度/自动进入两项静默不持久；翻槽后重启回槽 0），host 桩存储不校验键长故单测未拦截；新键名 ≤15 字符且键集合互不相交；旧键从未成功写入任何设备，零数据迁移。对端同步：`xiaozhi-esp32-embedded2-api.md` 下发链、`integration-test.md` IP 链路与条件项、`sleep_app.cc` / `sleep_themes.h` 键常量与 `static_assert`。

## 5. 主题包模型（服务端唯一托管 + 单文件容器下发 + 双槽热替换 · 不预制不硬编码）

> **本节为 20261103 重设计后的唯一格式真源**（需求 `20261103_sleep-theme-package`）：
> 投放单元 = **单主题单文件容器**；资源权威副本只在服务端；场景定义随包下发。
> 旧口径（`SLPK` 整包多主题归档 / 「底图 + 动画两个散装文件分别下载」形态）**作废**，不再作为实现依据。

### 5.0 总览

- **资源归属**：主题资源（底图 / 动画资源 / 场景定义）的**唯一权威副本在服务端** `xiaozhi-esp32-server/data/sleep/<scene_id>/`；
  设备端出厂**零主题资源**，`/assets/sleep/0/` 与 `/assets/sleep/1/` 仅各留一个 `KEEP.md` 占位（防 littlefs 格式化丢弃）。
- **投放单元**：一个主题 = 一个容器文件 `sleep_<scene_id>.sltp`（**单主题单包**）。
  设备一次下载即拿到该主题的完整内容 → 整包校验 → 解包到备用槽 → 翻活动槽生效（原子替换，失败回滚保持旧主题）。
- **发现入口**：服务端清单 `GET /xiaozhi/sleep/list` 返回 `data[]`（`id`/`name`/`path`/`cover` + **`pack`** 包文件名 + **`theme_pack_url`** 包直链）。
- **主动推送**：服务端 `xiaozhi` 消息 `action=update_sleep_theme`（含 `url` 指向某主题 `.sltp`）→ 设备等同「下载并热替换」（F-1 AC-10）。
- **下载地址权威顺序（20261105 纠正）**：① 推送消息给出的完整地址 → ② `self.sleep.start` 随调下发的 `theme_pack_url`（绝对直链，权威）→ ③ 清单 `theme_pack_url`（服务端权威，含真实 host/端口与容器文件名；设备端拉取 `GET <list_url>` 缓存，该接口**不要求用户鉴权**，未登录时仍返回 `data[]`）→ ④ 无下发直链 / 清单不可达 → **纯时钟兜底，不按 OTA 基址拼装回落**。睡眠态进入与下载流程不受影响。
- **离线兜底**：无任何已下载主题包时，睡眠模式以纯时钟呈现进入（F-1 AC-11），不拒绝进入、不崩溃。
- **枚举**：已下载主题 = 当前**活动槽**目录内成对 `sleep_<id>.jpg`（+ 可选 `sleep_<id>.fxz` / `sleep_<id>.scene.json`）的集合（F-1 AC-9）。

### 5.1 主题包容器格式 `SLTP`（Sleep Theme Package · v1）

单文件容器，头 + 索引 + 数据区 + 尾 CRC：

| 偏移 | 字段 | 类型/字节序 | 说明 |
| --- | --- | --- | --- |
| 0 | magic | 4 B ASCII `SLTP` | 容器标识 |
| 4 | version | uint16 **LE** | 容器版本，当前 = 1（非 1 直接拒绝，不猜测解析） |
| 6 | flags | uint16 **LE** | 保留 = 0（bit0 预留「条目数据二次压缩」，本版不用） |
| 8 | entry_count | uint16 **LE** | 条目数（≥ 1） |
| 10 | reserved | uint16 **LE** | 固定 0 |
| 12 | total_size | uint32 **LE** | 容器总字节数（含头、索引、数据区与尾 CRC） |
| 16 | index[entry_count] | 每项 **40 B** | 见下表 |
| 16+40×count | data[] | — | 各条目原始字节（**原样存放，不二次压缩**） |
| total_size-4 | crc32 | uint32 **LE** | 头 + 索引 + 数据区（不含本字段）的 CRC32 |

**索引项（40 B）**：

| 偏移 | 字段 | 类型 | 说明 |
| --- | --- | --- | --- |
| 0 | name | char[24] | 条目名，NUL 填充（**不带主题 id 前缀**，容器是单主题） |
| 24 | kind | uint8 | 1=`BG_JPEG` / 2=`FX_RES` / 3=`SCENE_DEF` / 4=`META_JSON` |
| 25 | reserved | uint8[3] | 固定 0 |
| 28 | offset | uint32 LE | 条目数据相对**容器起始**的偏移 |
| 32 | size | uint32 LE | 条目字节数 |
| 36 | crc32 | uint32 LE | 条目数据 CRC32 |

**条目名与 kind 约定（固定名，不随主题 id 变化）**：

| 条目名 | kind | 必需 | 内容 |
| --- | --- | --- | --- |
| `bg.jpg` | 1 | **是** | 底图（§5.2 口径） |
| `fx.fxz` | 2 | 否 | 动画像素资源（§5.2 口径；缺 → 该主题退化为静态底图） |
| `scene.json` | 3 | 否 | 场景定义（§5.3 口径；缺或非法 → 回落引擎内置同名场景 → 静态底图） |
| `meta.json` | 4 | 否 | 元数据（`id`/`name`/`version`/`generator` 等） |

**校验规则（逐条，任一失败 → 整包拒绝、不落正式名、不翻槽）**：

1. `memcmp(magic,"SLTP",4)==0`；
2. `version==1`（非 1 直接拒绝）；
3. `entry_count >= 1`；
4. `total_size == 实际字节数`；
5. 索引区不越界（`16+40×count + 4 <= total_size`）；
6. 每个条目 `offset >= 16+40×count` 且 `offset+size <= total_size-4`（不越界）；
7. 每个条目数据 CRC32 与索引 `crc32` 一致；
8. 必需条目 `bg.jpg` 存在且 `kind==1`；
9. `bg.jpg` 内容通过 §5.2 底图校验（baseline JPEG / 严格 360×360 / 4:4:4 采样）；
10. 若存在 `fx.fxz`（`kind==2`），其内容通过 §5.2 SFXZ 头校验；

> **实现分工（20261103 落地）**：判据 ①~⑧ 与 ⑪ 由**容器结构解析器**（设备端 `sleep_theme_pack.cc`
> 的 `SleepThemePack::Parse`）一次性判定；判据 ⑨⑩ 由**条目内容级函数**（`ValidateBgJpeg` /
> `ValidateFxRes`）承担，下载流程在解包时串联执行——底图非法 → 拒绝整包（不落盘不翻槽），
> 动画资源非法 → 该主题退化为静态底图（不拒绝整包）；判据集合与本节一致。
11. 尾部整包 CRC32 与 `[0, total_size-4)` 的 CRC32 一致。

**解包与落地（设备端，写入备用槽）**：

| 容器条目 | 落地路径（槽 = standby） |
| --- | --- |
| `bg.jpg` | `/assets/sleep/<standby>/sleep_<id>.jpg` |
| `fx.fxz` | `/assets/sleep/<standby>/sleep_<id>.fxz` |
| `scene.json` | `/assets/sleep/<standby>/sleep_<id>.scene.json` |
| `meta.json` | 不落盘（仅用于校验与排障记录） |

- 写入纪律：运行期只用 `fopen/fwrite/rename/remove`，**禁 `mkdir`**（littlefs VFS 会 assert）；槽目录由出厂镜像预置（仅占位 `KEEP.md`）。
- 顺序：全部条目先写 `<正式名>.tmp` → 条目级校验通过 → `rename` 落正式名（原子替换）→ NVS 翻 `sleep_slot`（SLEEP-CHA-1 键名）→ 重载渲染资源（不重启）。
- 任一步失败：删除 `.tmp`、不翻槽、保留旧主题，记警告。

**版本与兼容**：新增字段/条目须先改本节并同步服务端打包工具；旧版本容器按 `version` 拒绝而非猜测解析。

### 5.2 条目内容格式（逐字段）

| 条目 | 格式定义 | 设备端校验 | 实测大小范围 |
| --- | --- | --- | --- |
| `bg.jpg` | **baseline JPEG**（非渐进）、质量 95、subsampling=0（4:4:4）、optimize；宽高**严格 360×360**；解码输出 **RGB565 LE，259 200 B**；输出缓冲 **16 字节对齐**（PSRAM）；不接受 EXIF 旋转 | `jpeg_dec_parse_header` 成功 且 `width==360 && height==360` 且采样因子全为 1×1 且 `jpeg_dec_get_outbuf_len == 259200` 且 `jpeg_dec_process` 成功 | 44 646 ~ 56 449 B（参考六场景） |
| `fx.fxz` | **SFXZ**：偏移 0 = `SFXZ` ASCII(4 B)；偏移 4 = uint32 **LE** = 解压后原始长度 `raw`；偏移 8.. = **zlib 流**（level 9，含 zlib 头与 Adler32 尾）；**无版本号、无条目表** | `size >= 8` 且 `memcmp(ptr,"SFXZ",4)==0` 且 `tinfl(..., TINFL_FLAG_PARSE_ZLIB_HEADER)` 解压输出字节数 `== raw` 且 `sfx_res_parse(...) == 0` | 压缩后 26.4 ~ 147.1 KB；解压后 `raw` 69 ~ 483 KB（PSRAM `res_buf_`，≤0.5 MB） |

- **生成侧**（服务端托管，产物由参考工程工具链产出后入库）：底图 `make_scenes.py`（resize 360×360 LANCZOS → JPEG q95 / 4:4:4 / baseline）；动画 `pack_fx.py`（`b"SFXZ" + struct.pack("<I", len(raw)) + zlib.compress(raw, 9)`）。
- **设备端解码兼容性**（20261101 实测）：设备解码器 `esp_new_jpeg` 仅接受 **4:4:4 采样**——4:2:0（采样因子 1×2）底图 `jpeg_dec_parse_header` 解析失败、宽高读出 0×0（QEMU 实测）。故下载侧校验必须同时核对「严格 360×360」与「4:4:4 采样」，否则会出现「下载成功但呈现不出图」的隐性损坏。

### 5.3 场景定义条目 `scene.json`（数据驱动 · 服务端新增主题不改设备代码）

场景定义随包下发，设备按包内定义渲染；这是「服务端投放新主题、设备无需改代码/重新烧录」（F-1 AC-13）的载体。

```json
{
  "schema": 1,
  "id": "rain",
  "effects": [
    {
      "type": 20,
      "rect": [x0, y0, x1, y1],
      "p": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0],
      "stars": [[x, y, period_ms, phase_ms, peak]],
      "keys": [[t_ms, eye, mouth]]
    }
  ]
}
```

- 字段口径与参考工程 `sleep-os/tools/export_scenes.py` 导出的场景表**逐字段同构**（`type` 为效果类型枚举值；`rect` 为矩形左上右下；`p` 为类型相关参数，固定补齐到 16 个整数；`stars`/`keys` 为附属表）。
- **场景定义的权威来源 = 设备端引擎源码 `main/sleep/sleep_fx.c` 的内置场景表**，由服务端工具
  `data/sleep/tools/export_sleep_scene_def.py`（同构解析规则）导出为 `data/sleep/<id>/scene.json`
  并入库；导出物随主题包容器下发。引擎内置表同时保留为**兜底**（包内无定义时使用，见下方回落链）。
- 设备端解析：`cJSON` 解析 → 在 PSRAM 构造动态场景（effects 数组 + stars/keys 附属数组）→ 供引擎按既有 `sfx_scene_t` 语义消费；生命周期随主题加载/卸载（切主题、退出睡眠态时释放）。
- **回落链**：包内无 `scene.json` 或解析非法 → 引擎**内置同名场景**（现有六场景编译期表，作为兜底保留）→ 无同名内置场景 → 静态底图。三级回落均不崩溃、不中断睡眠态。
- 场景定义**不含音频**（音频唯一来源为服务端音乐流，见 F-2）。

### 5.4 本地枚举与切换

- 已下载主题 = 当前**活动槽**目录内成对 `sleep_<id>.jpg`（+ 可选 `.fxz` / `.scene.json`）的集合；`Find(id)` / `Next(id, step)` 据此循环枚举（F-1 AC-9）。
- 未知标识或缺失资源 → 该主题退化为静态底图；无任何可用主题 → 纯时钟呈现（F-1 AC-5 / AC-9 / AC-11）。

### 5.5 服务端托管目录与打包工具（xiaozhi-server 子工程）

- 托管目录：见 §6.1（`data/sleep/<scene_id>/` 内含散件源文件 + 打包产物 `.sltp` + 可选 `scene.json`）。
- 打包工具 `pack_sleep_theme.py`：由散件（`sleep_<id>.jpg` / `sleep_<id>.fxz` / 可选 `scene.json` / 可选 `meta.json`）打出 `sleep_<id>.sltp`，
  产出前**自校验**（§5.1 十一条判据的可离线子集：magic/version/count/条目 CRC/整包 CRC/必需条目齐备），超限显式报错（不静默截断）。
- 打包工具与设备端共用同一份判据口径（本节为唯一真源），避免两端漂移。

## 6. 服务端资源托管与打包（xiaozhi-esp32-server 子工程）

> 本 § 是**服务端侧**资源托管与产出的唯一定义处；设备侧口径见 §5。容器字节布局唯一真源在 §5.1，本 § 不重写。

### 6.1 托管目录 `data/sleep/`

```text
xiaozhi-esp32-server/data/sleep/
├── index.json                    # 场景清单（assets[]，见 6.2）
├── <scene_id>/                   # 每场景一个目录，目录名 = index.json 的 id
│   ├── sleep_<scene_id>.jpg      # 底图（§5.2 口径，由参考工程 make_scenes.py 产出）
│   ├── sleep_<scene_id>.fxz      # 动画资源（SFXZ，由参考工程 pack_fx.py 产出）
│   ├── sleep_<scene_id>.fx       # 动画源（未压缩，可选留存）
│   ├── scene.json                # 场景定义（§5.3 口径，可选；由 6.5 工具导出；缺 → 设备回落内置同名场景）
│   ├── sleep_<scene_id>.sltp     # ★ 主题包容器（§5.1 格式，由 6.3 工具产出；设备唯一下载单元）
│   └── manifest.json             # 既有（self.sleep.start 的 url 指向它）
└── tools/
    ├── pack_sleep_theme.py       # 主题包打包工具（见 6.3）
    └── export_sleep_scene_def.py # 场景定义导出工具（见 6.5：引擎源码 → scene.json）
```

- 命名：文件主名固定 `sleep_<scene_id>`，`<scene_id>` 与 `index.json` 的 `id` **严格一致**（大小写敏感）。
- **权威副本**：以上散件是主题资源的**权威副本**（唯一真源）；`.sltp` 是由散件派生出的**下发产物**（可由工具随时重建，不视为真源）。
- 既有兼容：场景目录内旧资源（`clock.bin` / `*.gif` / `manifest.json`）**保留不动**，不改变 `self.sleep.start/stop` 路径。
- 托管模式沿用既有 `sleep_handler`（仿 `data/emoji`、`data/clock`）；下发路由与防穿越见 `xiaozhi-server-api.md` §1.4。

### 6.2 清单文件 `index.json`

`assets[]` 每项：`id`（必填）/ `name` / `path`（缺省 = id）/ `cover` / **`pack`**（容器文件名，缺省 = `sleep_<id>.sltp`）/ **`theme_pack_url`**（容器直链，由 `handle_list` 运行时生成，**不写死**）。

- 设备据此发现可用主题并按需下载（F-1 AC-9）；字段缺省时 `handle_list` 已有跳过/兜底。
- **`theme_pack_url` 语义变更（20261103）**：由「场景目录基址」改为「**容器文件直链**」（`<base>/xiaozhi/sleep/download/<scene_id>/sleep_<scene_id>.sltp`），
  与 §5.1 的单文件容器投放单元一致；旧设备（按目录拼文件名）不兼容，属预期升级。

### 6.3 打包工具 `pack_sleep_theme.py`（服务端职责）

- 输入：场景目录的 `sleep_<id>.jpg` + `sleep_<id>.fxz`（+ 可选 `scene.json` / `meta.json`）；输出：同目录 `sleep_<id>.sltp`（§5.1 格式）。
- 实现约束：`struct` + `zlib`（仅整包 CRC 需要），零三方依赖（仿参考工程 `sleep-os/tools/pack_fx.py` 先例）。
- **产出前自校验**（与设备端同一判据口径，见 §5.1）：magic `SLTP` / `version==1` / `entry_count>=1` / `total_size` 自洽 / 必需条目 `bg.jpg` 齐备 / 每条目 CRC32 / 整包 CRC32。
- 容量上限：单主题容器 ≤ 1 MB，**超限显式报错**（不静默截断）。
- 产物入库：`.sltp` 与散件一并提交（服务端运行时直出文件，无构建期步骤），工具可重跑复现（同一散件 → 同一容器字节）。

### 6.4 容量

| 项 | 约束 |
| --- | --- |
| 单主题散件 | jpg ≈ 0.05 MB + fxz ≈ 0.15 MB ≈ 0.2 MB |
| 单主题容器 `.sltp` | ≈ 0.2 MB（散件原样存放 + 索引开销，**不二次压缩**） |
| 六主题容器合计 | ≈ 1.2 MB（服务端持有，无设备容量约束） |
| 设备侧双槽并存 | ≤ 0.4 MB/槽（单主题容器解包后 jpg+fxz+scene.json ≈ 0.2 MB/主题；设备同一时刻只驻留当前槽内容） |
| 旧资源不纳入 | `clock.bin`（1.73 MB）/ `*.gif`（4.69 MB）格式与设备端引擎不匹配，**不进容器** |

### 6.5 场景定义导出工具 `export_sleep_scene_def.py`（服务端职责）

- 输入：设备端引擎源码 `main/sleep/sleep_fx.c`（**场景表的唯一权威来源**：内置场景表）；
- 输出：`data/sleep/<id>/scene.json`（§5.3 schema：`schema` / `id` / `effects[]`），随后由 6.3 打包工具打进容器条目 `scene.json`；
- 实现约束：零三方依赖（`re` + `json`），解析规则与参考工程 `sleep-os/tools/export_scenes.py` 同构；
- 失败语义：解析不到任何场景 → 显式报错退出（不产出空文件）；
- 变更记录：20261103_sleep-theme-package 新增（随场景定义数据化落地）。

- 变更记录：
  - 20261022_sleep-mode 增轮新增主题清单（首次引入；出厂预置六主题条目）
  - 20261022_sleep-mode 增轮（用户纠偏回流）：删除烤入 `themes.json` 与六主题硬编码；改为「服务端清单发现 + 运行期下载 + 双槽热替换 + 动态枚举」，不预制不硬编码；新增服务端推送与离线兜底口径
  - 20261022_sleep-mode 二次回流（用户要求说明白格式）：明确主题包 = 单一归档 `.stpk`（§5.1 结构/校验/解包/版本）＋条目格式 jpg 与 SFXZ 逐字段定义（§5.2）；新增 §5.3 枚举、§5.4 服务端现状缺口、§6 服务端资源托管与打包（原误建于独立组件 `xiaozhi-server`，已合并回本组件 data-model）
  - 20261101 增轮（实现缺口回流，关联 20261021_sleep-mode）：§5.2 增补「成对文件逐文件下载」落地形态与 4:4:4 采样兼容性实测
  - 20261103 增轮（需求 20261103_sleep-theme-package，**格式重设计**）：§5 整段重写为 `SLTP` v1 单主题单文件容器（新增 AC-12 原子替换、AC-13 场景定义随包下发）；**作废** `SLPK` 整包多主题归档与「底图+动画两文件分别下载」两种旧落地形态；§6 明确服务端为**唯一权威副本**所在、`theme_pack_url` 改指容器直链、新增打包工具 `pack_sleep_theme.py` 与自校验口径

## 7. 移动端睡眠页数据契约与真实联调数据前置（20261108_sleep-real-e2e）

> 本节补齐并入轮遗留的 §7 悬空引用（`spec.md` F-8 / `mobile-ui.md` 曾引用 §7、§7.5 而本份只有 §1~§6），并按本轮真实链路定稿；移动端界面契约只引用不复制。

### 7.1 统一响应体（移动端语义端点唯一口径）

| 字段 | 类型 | 必填 | 说明 |
| --- | --- | --- | --- |
| `ok` | 布尔 | 是 | 业务成功与否，移动端统一请求封装据此归一 |
| `code` | 字符串 | 是 | 成功 `OK`；失败为具体错误码 |
| `message` | 字符串 | 是 | 结果描述 |
| `data` | 对象 | 否 | 业务数据（场景 / 状态 / 设备标识等） |

失败一律 `ok=false` 且带 `code` 与 `message`，永不以异常替代响应体；既有设备/工具侧 `/xiaozhi/sleep/*` 的 `{success,...}` 不在本节范围（DEC-1 按推荐定稿：仅新端点用本节）。

### 7.2 五类语义请求形状（移动端 → 服务端）

| 语义 | 方法与路径 | 请求体 | 服务端真实落点 |
| --- | --- | --- | --- |
| 定时 | `POST /xiaozhi/app/sleep/timer` | `{minutes}` | **服务端计时并控制睡眠时间**，到点由服务端真实下发 `self.sleep.stop`；设备与移动端均不自行计时（F-9/AC-10） |
| 白噪音 | `POST /xiaozhi/app/sleep/noise` | `{noise}`（真实场景 id 六档 `rain`/`fireplace`/`cafe`/`forest`/`ocean`/`purr`，UI 档位同名直发、无 `toRealSceneId` 映射；`20261202_sleep-six-scenes`） | 映射到清单中任一真实 `manifest.json` 场景，转调既有起播能力（F-9/AC-11） |
| 主题 | `POST /xiaozhi/app/sleep/theme` | `{theme}`（真实场景 id 六档 `rain`/`fireplace`/`cafe`/`forest`/`ocean`/`purr`，同名直发、无 `SLEEP_THEME_SCENE_MAP` 映射；**`20261202_sleep-ui-merge-scene` 后 UI 不再调用本端点**——主题绑定由 `/noise` 链路自动完成，端点保留作兼容；`20261202_sleep-six-scenes` 扩档） | **三态**：起播随调下发主题包直链、播放中改主题自动重新下发、未播放改主题不自动下发（F-9/AC-9、F-8/AC-28） |
| 播放 / 暂停 | `POST /xiaozhi/app/sleep/play` | `{playing}` | 转调 `self.sleep.start` / 状态维护，真实下发默认设备；起播场景 = 显式 noise（兼容）→ 最近一次映射/选定场景 → 默认 rain，`theme_pack_url` 恒与场景同 id（pack≡scene，F-9/AC-13 / server-api §1.10） |
| 停止 | `POST /xiaozhi/app/sleep/stop` | `{}` | 转调 `self.sleep.stop`，真实下发默认设备 |

路径与入出参的唯一定义处在 `xiaozhi-esp32-server-api.md` §1.7；本节只登记数据形状，不双写处理逻辑。

### 7.3 `sleep` 推送帧载荷（服务端 → 移动端）

帧形 `{"t":"evt","n":"sleep","s":<连接内单调递增>,"d":{...}}`；`d.deviceId` 必带，其余 `noise` / `playing` / `remain` / `theme` 均可选，移动端按增量回填 `sleep` 分区（F-8/AC-17）。帧序号与通道生命周期复用既有 app WS 契约，本轮不新增帧类型（DEC-2 按推荐定稿：复用 app WS）。

**档位合法集（`20261117_sleep-converge-real` 收敛、`20261202_sleep-six-scenes` 开放六档）**：`sleep` 分区 `noise` 与 `theme` 两字段的合法集为服务端真实场景 id `{'rain','fireplace','cafe','forest','ocean','purr'}`（`20261117_sleep-converge-real` 曾收敛 `{'rain','fireplace'}`，本轮 PAOPAO SleepOS 音源入库后开放六档；`wave`/`fire` 无真实音源、`theme` 四档 `star/moon/minimal/breath` 维持作废）。UI 档位 id = 请求体值 = 回填值，三者同名：`applySleepEvent` 回填不再做 `fireplace→fire` 归一（id 即 `fireplace`）；分区形状本身（`{minutes,noise,theme,playing,remain}`）零变更。服务端 `index.json` 登记六场景、四档补齐真实 `manifest.json` + mp3 音源（PAOPAO 提取，§7.4 / F-9/AC-11），零 DDL。

### 7.4 真实联调数据前置（既有表、零 DDL）

- 测试账号：运行期经既有 `/xiaozhi/user/register` 与 `/xiaozhi/user/login` 取得 JWT；账号 / 口令 / 地址经环境变量注入测试进程，用例与文档零真实凭据字面量、服务端日志不打印凭据。
- 默认设备：经既有 `/xiaozhi/device/bind` 与 `/xiaozhi/device/default` 写入 `t_devices`；设备标识取 QEMU 固件真实上报，不硬编码设备号（DEC-5 按推荐）。
- 登录态：设备侧清单与资源下载必须携带真实登录态，统一鉴权中间件**不加白名单豁免**（用户 CHK-5）；未登录时真实返回未授权且不触发设备下发。
- 场景资源：睡眠清单**只登记两个场景**，两个都必须有真实 `manifest.json` 与真实资源，其余四场景不登记（用户 CHK-3「砍掉」）；只用既有真实托管资源、不造假数据；**零建表 / 零改表 / 零索引变更，`sql/` 零改动**，按工程数据库规范不调用任何实体配置能力。

### 7.5 语义请求真实端点登记（原依赖缺口①，本轮补齐）

原口径为「端点未定义、移动端 `sim` 装配本地回环应答」；本轮改为**真实可达**，端点契约见 `xiaozhi-esp32-server-api.md` §1.7，移动端路径登记值保持同名不做替换。真实链路判据见 `integration-test.md` IP-12 / IT-12。

### 变更记录

- 2026-11-08（`20261108_sleep-real-e2e`）：新增本节（§7.1~§7.5），补齐并入轮悬空引用，登记统一响应体、五类语义请求、推送帧与真实联调数据前置；DDL 零改动。
- 2026-11-08（`20261108_sleep-offline-hint`）：新增离线提示文案键 `sleep.now.offlineHint`（zh / en，键集事实源 `xiaozhi-esp32-mobile/src/moecat/sleep/i18n-entries.ts`）；数据形状、请求与推送帧契约零变更（DM-CHA-02）。
- 2026-11-12（`20261112_sleep-switch-effective`）：§7.2 play 行补起播场景来源优先级与 pack≡scene、theme 行补「仅收真实清单场景 id（移动端四档经暂定映射上送）」；帧载荷与分区形状零变更（DM-CHA-03）。
- 2026-12-02（`20261202_sleep-ui-merge-scene`）：§7.2 `/theme` 端点标注「UI 不再调用、保留兼容」——主题绑定与下发由 `/noise` 链路自动完成（pack≡scene）；移动端分区 `noise` 与 `theme` 双字段同步同写（形状 `{minutes,noise,theme,playing,remain}` 不变）；端点/推送帧/DDL 零变更（DM-CHA-06）。
- 2026-12-02（`20261202_sleep-six-scenes`）：§7.2 noise/theme 请求体合法集扩为六档真实场景 id 同名直发（无映射不变）；§7.3 档位合法集改 `{'rain','fireplace','cafe','forest','ocean','purr'}`；服务端清单六场景 + 四档 manifest/mp3（PAOPAO SNZ1 提取）；分区形状 / 端点 / 推送帧类型 / DDL 零变更（DM-CHA-05）。
- 2026-11-17（`20261117_sleep-converge-real`）：§7.2 noise/theme 请求体改「真实场景 id `rain`/`fireplace` 同名直发、无映射」；§7.3 增档位合法集（noise/theme 均 `{'rain','fireplace'}`，UI id=请求体=回填同名）；分区形状 / 端点 / 推送帧类型 / DDL 零变更（DM-CHA-04）。

### SPEC 增量日志

| ID | 状态 | 方向 | 变更项编号级 | 原因 | 对端需求份回写 |
| --- | --- | --- | --- | --- | --- |
| DM-CHA-01 | done | 设计→需求 | §7.1~§7.5 / F-9 AC-1、AC-5、AC-7 | 真实链路需要明确的数据形状与「零 DDL」边界，防止测试以造数据冒充 | spec.md F-9、F-8 验收手段 |
| DM-CHA-02 | done | 设计→需求 | §7 变更记录 / F-8 AC-22 | 离线提示新增一个文案键，键集事实源在 i18n-entries.ts | spec.md F-8 AC-22、F-CHA-08 |
| DM-CHA-03 | done | 设计→需求 | §7.2 play/theme 行 / F-9 AC-13、F-8 AC-28 | 起播场景来源与 pack≡scene 定稿（DEC-S1）+ 主题四档暂定映射（DEC-S2）；请求/推送帧形状零新增 | spec.md F-9/AC-13、F-8/AC-28 |
| DM-CHA-04 | pending-impl-sync | 设计→需求 | §7.2 noise/theme 行 / §7.3 档位合法集 / F-8 AC-7~12、AC-28 | 用户报主题/白噪音档位与真实场景错配（跳回/一个背景）；收敛为真实场景 id 同名直发 | spec.md F-8 能力表 ③④、AC-7~12、AC-28、F-CHA-10；design.md D-CHA-11 |

### 7.6 变更记录（2026-11-08 答复回写）

- 按 CHK-1 / CHK-3 / CHK-5 回写 §7.2 定时 / 主题 / 白噪音三行、§7.4 场景与登录态；CHK-7、DEC-1、DEC-2、DEC-5 按推荐定稿，「待裁定」字样清除。契约冻结。

## 7.6 20261110_sleep-playback-controls 推帧与分区语义增量（设计冻结待确认）

- `sleep` 帧字段集合**零新增**（`{noise?, playing?, remain?, theme?}` 均可选，§7.4 不变），仅收紧语义：

| 场景 | 帧载荷 | 分区结果 |
| --- | --- | --- |
| 暂停 | `{playing:false}`（不带 `remain`） | `playing=false`，`remain` 保持 |
| 恢复 | `{playing:true}` | `playing=true`，`remain` 保持 |
| 终止 | `{playing:false, remain:minutes*60}` | `playing=false`，剩余重置为档位总秒数 |
| 播放态改白噪 | `{playing:true, noise:<真实场景 id>, theme:...}` | 场景与主题按帧回填，剩余不动 |
| 计时设置 | `{remain:minutes*60}` | 仅剩余更新 |

- 分区写入回滚（F-8/AC-27）：点击前取 `SleepSliceState` 快照，请求失败时经登记模块唯一写入口 `writeSleep(snapshot)` 一次性写回；`applySleepEvent` 增量语义不变，避免失败回滚与推帧竞争。
- `SLEEP_API_PATHS` 路径登记、`sleep` 分区形状与初始值零变更。
