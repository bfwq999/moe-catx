# 接口设计：xiaozhi-esp32-scripts 子工程（现状）

- 契约来源：本文件即宿主侧打包工具的设计契约定义处；其**产物**的二进制格式以 `data-model.md` §1~§3 为唯一真源（本工具是该格式的唯一生产者，见 `data-model.md` §3 末段）。
- 宪法符合性：通过（纯宿主侧 Python 工具，不进固件、不触碰 `framework`/`board`/`main`；仅产出资源，由 embedded2 在 `main/assets/clock/` 烤入只读资源分区）。
- 分层：本工具是**生产者侧**；设备侧消费契约见 `embedded2-api.md`（§1.6~§1.8 装载与按名惰性读取），格式细节见 `data-model.md`。

## 0. 角色与代码落点

- **角色**：CLKP 单文件容器（**时钟主题** E1——不是 App 侧那个「主题包」E3；术语消歧见 `spec.md`「关键业务实体」）的唯一生产者。把参考工程的美术素材与元数据，编码打包成设备侧 `ClockTheme::Load` 直接消费的 `.bin`。
- **真实落点**：目录 `xiaozhi-esp32-scripts/make_clock_assets/`（as-built 逐文件清单见 §0.1，唯一真源）——纠正 `embedded2-api.md`（原 §3.1，现其 §0.1）曾载旧落点（embedded2 `tools/`）与 `tasks.md` T-10。

- **关键纠正**：打包工具**不落在** embedded2 工程的 `tools/` 下，也不进固件构建；它是 scripts 工程的一个独立宿主脚本，输出文件经镜像生成器烤入 `main/assets/clock/clock.bin`（出厂路径见 `data-model.md` §4）。

### 0.1 功能代码文件结构（代码落点）

> 本节列本工具在 `xiaozhi-esp32-scripts/` 的**代码落点**（as-built，2026-10-27 逐文件核对）；标注约定：`★` = 本需求新增/修改，`输入` = 美术/参考素材非本工程产出，其余为复用不改动。工具契约见 §1；本节非对外契约，变更不触发跨子工程评审。

```text
xiaozhi-esp32-scripts/
├── make_clock_assets/                   ★ 本需求新增（整目录）
│   ├── build_clock_theme.py             ★ §1 打包主程序（CLKP 唯一生产者；产出写 --out，stdout 打印条目清单与整包 CRC）
│   ├── art/                             输入（美术/参考工程素材）
│   │   ├── meta.json                    输入：布局元数据（time/date/weekday 框、digits 步进、grid 渐变取样表、兜底色）
│   │   ├── clean/base.png               输入（唯一底图，20261028 用户拍板）：由 `clean/day1.png` 另存而来；
│   │   │                                   打包器只读它产出唯一的 `bg` 条目（回归后取代七天轮换读法）
│   │   ├── clean/day1.png ~ day7.png    输入（DEC-8 前旧口径残留）：参考工程随仓带来的七天轮换底图，其中
│   │   │                                   day1 已选定为单底板来源；as-built 脚本 L138 读 clean/day{d}.png
│   │   │                                   产 bg/1..bg/7——与本契约 §1.2 冲突，以 §1.2 为准
│   │   ├── anim/eyes.json               输入：眨眼补丁盒与节律
│   │   ├── anim/eyes_alpha1~7.png       输入：眼睑补丁 alpha 通道（七天下标同属 DEC-8 前口径，单底板下回归为单套）
│   │   ├── anim/eyes_alt1~7.png         输入：眼睑补丁备选帧（未参与打包，冗余留档）
│   │   └── src/                         输入：参考源素材（不直接参与打包）
│   ├── tools/anim_spec.py               输入（可选）：发光层定义 GLOWS；缺失则本次打包不含发光层
│   └── preview/                         ★ 新增（开发辅助，非打包链路）：index.html / assets.js /
│                                          猫咪表盘本地预览.html / 七天效果图.png——素材与效果的本地预览核对
├── check_clock_eaf.py                   ★ 新增（配套校验）：host 侧时钟 EAF 资源完整性检查（镜像固件
│                                          gfx_eaf_dec 解码口径，区分坏资源与运行期缺陷）
├── parse_clock_eaf.py                   ★ 新增（配套工具）：EAF 容器解包查看
├── tests/                               复用：既有脚本工程测试目录——本工具暂无 pytest/单测落点（见下）
└── （产物去向）clock.bin                经镜像生成器烤入 embedded2 `main/assets/clock/`，或下发 server 路由更新（§2）
```

- **落点纪律**：
  1. 工具与素材集中在 `make_clock_assets/` 一个目录，不侵入 `ci/`、`release.py` 等既有脚本工程结构；不进固件构建。
  2. 素材编码一律复用 `Pillow`/`numpy` 成熟能力（§3），不自研编解码。
  3. EAF 配套校验落 scripts 根目录（`check_clock_eaf.py`/`parse_clock_eaf.py`），与打包工具解耦。
- 测试现状（as-built）：本"打包→解析往返"回归护栏已由**服务端**落地——`xiaozhi-esp32-server/tests/test_clock_containers.py` 消费 `core/utils/clock_container.py` 校验容器与清单（见 `xiaozhi-server-api.md` §0）；scripts 侧 `tests/` 暂无本工具用例，原"测试落点建议"仍为待补项。
- **已决口径（DEC-8，本文件即契约、非待拍板项）**：`§0/§1.1/§1.2/§1.4` 的「单张固定清洁底图 `clean/base.png` → 唯一 `bg` 条目」即冻结契约，与 `data-model.md` §1.1（12 偏移改 4 字节保留位、移除 `days`）/§2（去 `days` 数组）、`embedded2-api.md` §1.2/§1.9「固定底图（同一张）」、`spec.md` F-1「与星期/时刻无关，恒为同一张」四处一致；DEC-10 另定 `anim` 收敛为单个条目、遮罩/补丁去星期下标。
- **实现欠账（违反本契约，须按本契约回归，不构成契约口径）——已于 20261028 收敛轮清账**：as-built 脚本曾读 `clean/day1~7.png` 产 `bg/1..bg/7`、写 `layout.days` 数组、`buf[12]=DAYS`，设备侧 `clock_theme.cc` 亦按 `bg/%d`/`anim/%d` 取当日、`clock_layout.h` 缺 `days` 即判容器不可用。本轮（T-17/T-18）已回归：脚本只读 `clean/base.png` 产单条 `bg`，`layout` 为顶层 `time`/`date`/`weekday`/`tint`，header 偏移 12 置 0，条目一律无星期下标；设备侧同步回归。**同轮顺带修正两处生产者缺陷**：① `total_crc32` 原只覆盖载荷，与 `data-model.md` §1.1 及设备侧 `ClockUpdater::VerifyDownloadedFile`（按 header 之后全部字节校验）不符，会导致打包产物被设备判为校验失败；② 条目名超长原为「补齐后截断」，改为先判长再补齐（超长抛 `ValueError`）。另新增 `make_default_theme.py`（工具脚手架）：把 DEC-8 前的历史七天容器重打包为内置默认主题并输出固件 rodata 源。
- 变更记录：
  - 20261028（20261027_clock-theme-day-independent 续）用户拍板单底板来源：`clean/day1.png` 另存为 `clean/base.png`；§1.2 补底图来源与「布局取 meta.json 的 `1` 组上提顶层键 + 补 `weekday` 盒」的回归口径
  - 20261027_clock-theme-day-independent 回补（20261028）：七天底图口径由「契约回查项（须用户拍板）」改定为「已决契约 + 实现欠账」——契约恒为单张 `clean/base.png` → `bg`（DEC-8）、`anim`/遮罩/补丁去星期下标（DEC-10），as-built 七天实现标明为旧口径未回归、须按契约改正
  - 20261027_rebuild-clock-theme 按规范补 as-built 代码文件结构：逐文件核对——补入漏列的 `preview/`、`eyes_alt1~7.png`、`check_clock_eaf.py`/`parse_clock_eaf.py`；标注底图口径由「单张 base」到「七天 day1~7」的实现演进为契约回查项；更新测试现状（往返护栏已落 server 侧）
  - 20261027 同日按用户要求将本节由 §4 前移至 §0.1（目录结构放前面）

## 1. 工具契约

### 1.1 调用形态

```bash
python3 build_clock_theme.py \
    --art /path/to/art \
    --size 360 \          # 设计基准边长（默认 360，须与 data-model.md §1.1 design_size 一致）
    --quality 88 \        # 底图 JPEG 质量（默认 88）
    --out clock.bin       # 输出容器路径
```

- 入参：
  - `--art`（必填）：参考工程的 `art/` 目录，须包含 `meta.json` 与 `clean/base.png`（单张固定底图）。
  - `--size`（默认 360）：设计基准边长；决定所有坐标与底图导出分辨率。
  - `--quality`（默认 88）：底图 JPEG 压缩质量，影响包体体积（预算 1 MiB，见 `data-model.md` §4）。
  - `--out`（必填）：输出 `.bin` 路径。
- 出参：写入一个 CLKP 容器文件；标准输出打印条目清单（名称/字节数）与整包 CRC32 摘要。
- 失败语义：缺少 `meta.json` 或 `clean/base.png` → 打印 `[error]` 并以退出码 `1` 终止；此为硬失败，不产出残缺文件。
- 降级语义（非致命）：未找到 `tools/anim_spec.py` → 打印 `[warn]` 并**本次打包不含发光层**继续产出（容器仍合法，仅 `anim` 的 `glow_count=0`）。

### 1.2 输入素材契约

| 素材 | 路径 | 必需 | 用途 |
| --- | --- | --- | --- |
| 底图 | `art/clean/base.png` | 是（单张固定） | 固定底图源（由 `clean/day1.png` 另存，20261028 用户拍板选定；不含星期字，星期走文本层见 DEC-11）；重采样到 `--size` 后编码为 JPEG 存入 `bg` |
| 布局元数据 | `art/meta.json` | 是 | `time`/`date`/`weekday` 框、`digits` 步进、`grid` 渐变取样表、`colon`/`datecol` 兜底色 |
| 眨眼定义 | `art/anim/eyes.json` | 否 | 有则产出 `patch/eyes` 与眨眼段 |
| 眨眼 alpha | `art/anim/eyes_alphaN.png` | 否（与 eyes.json 配对） | 补丁 alpha 通道；缺失则不打包眨眼 |
| 发光定义 | `tools/anim_spec.py` 的 `GLOWS` | 否 | 有则产出 `mask/<i>` 与发光段 |

- **单底板下的布局取值（回归口径）**：`meta.json` 现有七天组（顶层键 `1`..`7`），回归后取 **`1` 组**（与 `base.png` 同源）的 `time`/`date`/`grid`/`colon` 上提为顶层键，另补 `weekday` 盒（DEC-11），不再输出 `days` 数组（对齐 `data-model.md` §2）。
- 坐标换算：源素材尺寸 → 设计基准 `--size` 的缩放因子 `s = size / src_size`，所有框坐标与步进按 `s` 线性缩放（与设备侧"设计坐标"口径一致；面板不等于基准时由设备端居中留边，见 `design.md` §1.4）。
- 渐变取样表：`meta.json` 的 `grid` 为 4×6×3（RGB），原样落入**顶层** `layout.tint.grid`；取样区矩形 `tint.x0/y0/x1/y1` 取自时间绘制盒，作为 `time`/`date`/`weekday` 三者共用的渐变取样区（`data-model.md` §2）。

### 1.3 输出格式契约（对齐 `data-model.md`）

> 本工具是 `data-model.md` §1~§3 的**唯一生产者**，下列每一项都必须与数据模型逐字节对齐，否则设备侧 `ClockTheme::Load` 判为损坏（AC-4）。

| 维度 | 约束 | 对齐章节 |
| --- | --- | --- |
| Header | 32 字节、小端；`magic=CLKP`、`version=1`、`design_size=size`（偏移 12 的 4 字节为保留位，置 0；`days` 字段已移除） | `data-model.md` §1.1 |
| 条目表 | 每项 32 字节；`name` 16 字节（ASCII、不足补 `\0`）、`offset`/`size`/`crc32` 各 4 字节、末 4 字节保留 | `data-model.md` §1.1 |
| 条目构成 | `layout`(1) + `bg`(1) + `anim`(1) + `mask/<i>`(按需) + `patch/eyes`(按需) + `patch/steam`(按需) | `data-model.md` §1.2 |
| 载荷对齐 | 各条目载荷按 4 字节对齐填充 | `data-model.md` §1.1（4 字节对齐） |
| CRC | `total_crc32` = header 之后全部字节的 CRC32；`header_crc32` = header 前 24 字节 CRC32；每条目 `crc32` = 该载荷 CRC32 | `data-model.md` §1.1 |
| `bg` | JPEG baseline，解码目标 RGB565 小端 | `data-model.md` §1.2 |
| `anim` | 二进制：发光段（glow_count + 各段 `x/y/w/h` + `color` + `pad` + `period/phase/lo/hi` + `mask_name`）→ 眨眼段（`has_eyes` + 盒 + `kind` + `period` + `patch_name`）→ 热气段（`has_steam`，本版恒 0） | `data-model.md` §3 |
| `mask/<i>` | `w`/`h`(u16) + 每像素 1 字节（高 4 位元素强度、低 4 位柔光） | `data-model.md` §1.3.1 |
| `patch/eyes` | `w`/`h`(u16) + RGB565_LE 像素 + 每像素 alpha(0..255) | `data-model.md` §1.3.2 |
| `layout` | JSON：`version=1`、`design=size`；顶层 `time`/`date`/`weekday` 各含 `x/y/w/h/size/adv/adv_colon/color`；渐变取样区 `tint`（`x0/y0/x1/y1`+`grid`）为**顶层独立键**、三者共用（见下注） | `data-model.md` §2 |

- **布局键对齐注**：脚本产出的 `date` 行步进键为 `adv_colon`（斜杠复用冒号窄步进 `adv*0.6`）；设备端 `clock_layout.h` 读取的也是 `date.adv_colon`（L247-248），二者一致。`data-model.md` §2 原文字误作 `adv_slash`，已回归修正为 `adv_colon`，设计份现已自洽。
- **热气本版恒缺**：参考工程未随仓提供 `steam.png`，脚本一律 `has_steam=0`；格式已预留，素材齐备后无需改设备端（与 `data-model.md` §3 末段一致）。

### 1.4 不变式（生产者纪律）

- 单张固定底图必须存在（`clean/base.png` 产出 `bg` 条目），缺失即硬失败（对应 AC-1 底板齐备）。
- 产出的整包 CRC32 与各条目 CRC32 必须与文件实际字节一致（否则设备侧判损坏，AC-4/AC-12）。
- 包体体积须落在 1 MiB 预算内（超出由设备侧下载拦限，AC-12）；`--quality` 是主要调优旋钮。
- 容器主版本恒为 1；任何不兼容的格式演进须升 `version` 并同步 `data-model.md` 与设备侧解析。

## 2. 跨工具流程

- **触发源**：构建出厂镜像前，或运营需要重新生成主题包时手动运行。
- **入口**：`build_clock_theme.py` 的 `main()`。
- **关键调用链**：读 `meta.json`/底图 → 缩放编码 `bg` + 构造 `layout`（含 `weekday` 盒）→ 读 `anim_spec.py`/`eyes.json` 构造 `anim`/`mask`/`patch` → 组装 Header + 条目表 + 对齐载荷 → 填 CRC → 写 `--out`。
- **下游衔接**：输出 `.bin` 经镜像生成器烤入 `main/assets/clock/clock.bin`（出厂），或经 `xiaozhi-server` 的下载路由下发做更新（见 `xiaozhi-server-api.md` §1.2）。

## 3. 依赖与可重复性

- 运行时依赖（宿主侧，不进固件）：`Pillow(PIL)`、`numpy`；标准库 `argparse/json/struct/zlib/ast`。
- 可重复性：相同 `--art`/`--size`/`--quality` 应产出字节一致的容器（除 JPEG 编码确定性外，结构字段确定）；整包 CRC32 作为产物指纹，便于下游比对。
- 与基础设施复用纪律（`constitution` I-8.2）：美术编码（PNG 缩放、JPEG 编码、RGB565 转换、高斯模糊遮罩）直接复用 `Pillow`/`numpy` 成熟能力，不自研。

（代码落点文件结构已前移至 §0.1。）
