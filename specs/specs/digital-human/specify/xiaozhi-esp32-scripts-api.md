# scripts-api.md — digital-human 工具链接口设计（按子工程：xiaozhi-esp32-scripts）

> 范围：`xiaozhi-esp32-scripts/make_human_assets/`（资源工具工程）。工具脚本本体按仓库豁免条款不建独立 spec，但其**产物格式**是设备端与服务端的契约（本文件即该契约，对应 `./data-model.md` §1/§2）；脚本按本组件五件套维护。
>
> **契约分层（C-0）**：§1 为**对外契约接口**（CLI 命令 + 产物格式，带稳定性标注 + 变更记录）；§2 为**跨接口/全局流程**（打包 → 部署 → 校验链路）；§3 为**内部模块边界说明**（解码/预览引擎，非对外契约）。

## 1. 对外契约接口（C-1）

### 1.1 工程结构（契约背景）
```
xiaozhi-esp32-scripts/make_human_assets/
├── make_human_assets.py           # 统一入口：打包 → 部署活动槽 → 校验（路径自推导，勿硬编码工作区绝对路径）
├── pack_rig.py                    # 主题源 → 单文件 XZRG v3 包（RGB565+A8 紧凑 + zlib，自校验 + --verify 反向校验）
├── pngio.py                       # 零第三方依赖 PNG 解码（8bit / colortype 2|6 / 非隔行 → RGBA8888）
├── themes/
│   ├── paopao/                    # 主题源：theme.json（v3）+ 引用 PNG（唯一数据源）
│   ├── robot/                     # 第二数字人主题源（20261030_dh-multi-theme）：由 tools/gen_robot_theme_src.py 生成并入仓
│   └── _legacy/paopao-v1/         # 旧形态归档，不参与任何构建与校验
├── tools/gen_robot_theme_src.py   # 零第三方依赖生成 robot 主题源（几何部件 PNG + theme.json + cover.png）
└── human_preview/                 # 开发机预览（Vite+TS）：直读 ../themes，多主题切换
```

### 1.2 `python3 make_human_assets.py [--no-extract]`  [覆盖 AC-46, AC-47, AC-48]  [稳定性：契约不变]
- 入参：`--no-extract`（可选，跳过 dh_extract_config 抽标定）。
- 出参：退出码 0 = 全过；非 0 = 任一步失败（打包/部署/校验）。
- 失败语义：主题源缺图/多余图/结构非法 → 非零退出码明确报错（F-5/AC-48）；部署目标缺失同理。
- 兼容策略：统一入口三步链（打包→部署→校验）语义不变（F-5/工程约束）。
- 处理逻辑：`pack_rig.py` 打包 → 部署到 `xiaozhi-esp32-embedded2/main/assets/xiaozhi/0/emote.bin` → 校验（反向校验）。
- 变更记录：
  - `20261019_rig-engine` 产物由旧 dhpack 换代为 XZRG v2 单文件包
  - `20261019_toolchain` 工具链收敛（预览改前端工程化）

### 1.3 `python3 pack_rig.py --theme <id>`  [覆盖 AC-46, AC-47, AC-48, AC-73]  [稳定性：换代不回归]
- 入参：`--theme <id>`（主题目录名，相对 `themes/`）。
- 出参：打出 `themes/<id>/emote.bin`；打印引用图片数与压缩后字节数；退出码 0/非 0。
- 失败语义：坏输入（打包期拒绝）非零退出码——① 主题描述缺图引用；② 未被引用的多余图片；③ 描述结构非法（缺 `parts`/部件指向不存在 parent）；④ 非法主题版本或引擎名（`engine != rig/v3` 或 `version != 3`）；⑤ 图片位深或颜色类型不支持（仅 8bit colortype 2/6 非隔行）；⑥ 图片文件损坏（无法解码）；⑦ 某素材压缩后体积 > 展开尺寸（异常，应远小于）；⑧ 主题 `cards` 声明非法——`expr` 指向的形象不存在 / `symbol` 重复 / `standard` 不在标准表情清单内 / 卡缺 `symbol`·`name`·`desc`（任一 → 非法主题源，AC-105；清单口径见 `../data-model.md` §8/§9）。
- 兼容策略：产物格式（XZRG v3）与主题源 v3 口径；**不再产出旧 XZRG v2 包**（AC-73，旧包在加载期拒绝、由更新闭环重下发）；主题可不声明 `cards`（该主题无 LLM 表情菜单，提示词渲染空段，不判非法，AC-107）。
- 处理逻辑：读 theme.json + 引用 PNG → 零依赖解码 → 每素材 RGBA8888 量化 RGB565+A8（3B/px）→ 逐素材 zlib 压缩 → 组装 HDR/entries/pool/blob（blob 为各素材压缩流拼接）→ 写入单文件。
- 变更记录：
  - `20261019_rig-engine` 单文件免解码 RGBA 平铺包
  - `20261028_dh-pack-shrink` 产物换代为 XZRG v3（RGB565+A8 紧凑 3B/px + 每素材独立 zlib 流；version 2→3、format 0→1；不再向后兼容旧 v2 包）
  - `20261116_standard-emotion-set`（API-CHA-05 / API-CHA-06）新增失败语义 ⑧：表情项挂的 `card`（表情卡名）不在表情卡清单内 → 打包期拒绝（清单取值口径见 `../data-model.md` §8；AC-107）

### 1.4 `python3 pack_rig.py --verify <file.bin>`  [覆盖 AC-47, AC-48, AC-73]  [稳定性：换代不回归]
- 入参：`--verify <file.bin>`（待反向校验的包）。
- 出参：退出码 0 = 合法；非 0 = 明确失败原因。
- 失败语义：坏包（反向校验拒绝）——magic 改坏 / version 非 3 / CRC 篡改 / 截断文件体 / entry 表越界 / 像素格式非 1 / 某 entry 的 size>w*h*4 / 某 entry 的 zlib 流 inflate 失败或解压尺寸 ≠ w*h*4（压缩数据损坏）/ meta 段非法。
- 兼容策略：校验口径与设备侧 `rig_pack_check` 同源（F-11/AC-59）；旧 XZRG v2（version=2）以 version 不支持明确拒绝（AC-73）。
- 处理逻辑：按数据模型 §2 字段逐项校验；合法包断言——JSON 段与源 theme.json 逐字节相同、entry_count==引用图片数、每个 entry 区间在 blob 内互不重叠且 4B 对齐、每个压缩流可独立 inflate 且解压尺寸==w*h*4、存在既有 `a=255` 也有 `0<a<255` 的像素（双向锚定）。
- 变更记录：
  - `20261019_rig-engine` 校验对象换代为 XZRG v2
  - `20261028_dh-pack-shrink` 校验对象换代为 XZRG v3（增压缩流 inflate 失败 / 解压尺寸不符类）

### 1.5 `node tests/validate.mjs` / `npx tsc --noEmit`（human_preview）  [覆盖 AC-58, AC-59]  [稳定性：契约不变]
- 入参：无（headless 校验主题列表与结构 / 类型检查）。
- 出参：退出码 0 = 通过；非 0 = 失败（结构不符 / 类型错误）。
- 失败语义：主题结构不符 → 非零退出码。
- 兼容策略：预览引擎与设备端 rig 同源同规则（F-11/AC-59）。
- 处理逻辑：解析 `themes/` 下全部主题目录；预览工程类型检查零错误；引擎三件套（`src/engine/{schema,rig,render}.ts`）自参考实现移植。
- 变更记录：`20261019_toolchain` 预览改前端工程化、类型检查纳入契约。

### 1.6 `python3 make_human_assets.py --theme <id> --deploy-server-data <server_data_dir> [--server-file <name>] [--cover <src.png>] [--title <展示名>]`  [覆盖 AC-78]  [稳定性：新增]
- 入参：`--theme <id>`（必填，主题源目录名）；`--deploy-server-data <dir>`（服务端运行数据目录，通常为 `xiaozhi-esp32-server/data`）；`--server-file <name>`（可选，服务端仓库内的资源文件名，默认取主题 id；出厂主题需显式传 `emote` 以保持既有文件名）；`--cover <src.png>`（可选，封面来源，默认 `covers/<id>.png`——**封面刻意放在主题源之外**，因为打包要求「主题源目录内不得有未被主题描述引用的 PNG」）；`--title <展示名>`（可选，登记进索引的展示名，缺省取主题描述里的 `meta.name`）。
- 出参：退出码 0 = 打包 + 校验 + 部署全过；非 0 = 任一步失败并明确报错。
- 失败语义：主题源不合法 → 打包期失败（同 §1.3）；目标数据目录不存在 → 非零退出码（不静默建错目录层级）；封面缺失 → 非零退出码（封面是移动端可见性的必需产物）；索引写入失败（权限/JSON 损坏）→ 非零退出码且**不改变已登记的既有条目**。
- 兼容策略：部署只追加/覆盖**本主题**的登记项与资源文件，**不动其它主题条目**（出厂主题与其它主题并存）；资源文件名后缀满足既有下载路由白名单；打包与反向校验链路（§1.2/§1.3/§1.4）语义不变；不给出本参数时行为与旧版完全一致（仍按 §1.2 部署到设备出厂活动槽，可用 `--no-deploy` 跳过）。
- 处理逻辑：打包产出 `themes/<id>/emote.bin` → 复制资源文件到 `<dir>/xiaozhi/<file>.bin` → 复制封面到 `<dir>/xiaozhi/covers/<id>.png` → 读取并更新 `<dir>/xiaozhi/index.json`（同 id 覆盖登记项，无则追加）→ 对部署产物跑 §1.4 反向校验。
- 变更记录：`20261030_dh-multi-theme` 新增（把「新增/更新主题」从「仅器材件部署」扩展到「服务端主题仓库部署 + 索引登记」，使新主题部署后即可被服务端清单列出）。

### 1.7 `python3 tools/gen_robot_theme_src.py`  [覆盖 AC-78]  [稳定性：新增]
- 入参：无（产出固定在 `themes/robot/`）。
- 出参：退出码 0 = 主题源已生成且可被 §1.3 打包；非 0 = 失败。
- 用途：以零第三方依赖方式生成第二个数字人主题（机器人）的主题源——几何部件 PNG + `theme.json`（v3 / rig/v3）+ `cover.png`；供 readonly 多主题切换链路验证与 CI 复现，产出入仓。
- 失败语义：产出的主题源不合结构契约（引用缺失/多余 PNG/meta 非法）→ 后续打包失败并以非零退出码暴露（不自造宽松校验）。
- 兼容策略：主题源形态遵循既有 V20 口径（图片部件 + 单一主题描述、无中间二进制），与手绘主题（paopao）走同一条打包链路，引擎侧零改动。
- 变更记录：`20261030_dh-multi-theme` 新增（低成本生成第二主题，避免为验证链路而引入美术资产依赖）。

### 1.8 `python3 tools/make_theme_cover.py --theme <id>`  [覆盖 AC-78]  [稳定性：新增]
- 入参：`--theme <id>`（必填，主题源目录名）；`--out <png>`（可选，默认 `covers/<id>.png`）。
- 出参：退出码 0 = 封面已生成；非 0 = 失败（缺主题源 / 素材解码失败）。
- 用途：从主题源按主题描述的 parts 顺序把当前图片（image 或首帧）按摆位 alpha-over 合成一张封面图，供移动端列表辨识；封面刻意在**主题源之外**（打包要求主题源目录内不得有未被主题描述引用的 PNG）。
- 失败语义：素材不可解码 → 明确报错（复用 §1.3 的解码守卫，不做猜测转换）。
- 兼容策略：只产出封面 PNG，不参与打包与设备侧链路；主题源形态（图片部件 + 单一描述）不变。
- 变更记录：`20261030_dh-multi-theme` 新增（出厂主题封面生成；robot 主题的封面由 §1.7 生成脚本自带产出）。

### 1.9 打包时生成表情预览图（`20261106_dh-expr-pack-ui`）  [覆盖 AC-94]  [稳定性：新增]
- 入口：`python3 make_human_assets.py --theme <id> --deploy-server-data <server_data_dir>`（§1.6 链路内同步执行，不单列命令）。
- 行为：打包/部署主题包时，从主题源同步生成每个表情的静态预览图（PNG），输出到主题仓库主题根目录（如 `previews/<expr_id>.png`），并登记进 `data/xiaozhi/index.json` 对应项 `expressions[].icon`。
- 边界：预览图**不进设备 bin**（不影响打包产物与设备资源）；仅供服务端 §1.7 asset 路由读取与移动端明细页缩略。
- 失败语义：预览图生成失败须使部署失败（不留半登记态）；反向校验（§1.4 `--verify`）不受影响。
- 变更记录：`20261106_dh-expr-pack-ui` 新增（CHK-2 裁决：缩略图来自打包时生成的预览图、不进设备 bin、仅供移动端预览）。

### 1.10 主题表情卡声明与部署登记（`20261116_standard-emotion-set`）  [覆盖 AC-105, AC-107, AC-112]  [稳定性：新增]
- 入口：`python3 pack_rig.py --theme <id>`（§1.3）与 `python3 make_human_assets.py --theme <id> --deploy-server-data <dir>`（§1.6）链路内生效，不单列命令。
- 行为：主题源可声明顶层 `cards[]`（每张卡 `{symbol, name, desc, expr, standard}`；卡与形象**多对一**）；打包期校验（§1.3 失败语义 ⑧）；卡声明随主题描述进入设备包，并随**部署登记**写入服务端主题索引（`index.json` 主题条目增 `cards[]` 原样登记），供服务端渲染提示词表情清单与解析下发（`xiaozhi-esp32-server-api.md` §1.11）。
- 标准表情清单：跨仓唯一真源落在本工程共享数据目录（已裁定 CHK-5），供本工程打包校验（`standard` 合法性）与服务端读取（心情值权重与符号兜底映射）共同消费；本工程不得私改一份本地副本。
- 边界：主题可不声明 `cards`（无 LLM 表情菜单，不判非法）；现有 paopao（15 形象）/ robot（6 形象）主题的卡面数据（15 + 6 张卡的 symbol / desc / standard）**由 AI 起草、用户审**（CHK-4 已裁定）。
- 失败语义：非法卡 → 打包失败（不留半成品产物）；无 `cards` → 不失败。
- 变更记录：`20261116_standard-emotion-set`（API-CHA-05/06/07）新增。

## 2. 跨接口/全局流程（C-2）

### 2.1 打包 → 部署 → 校验链路（F-5 / 工程约束）
```
themes/<id>/ (theme.json + PNG)
   │ pack_rig.py --theme <id>
   ▼
themes/<id>/emote.bin  (XZRG v3 单文件，RGB565+A8 紧凑 + zlib)
   │ make_human_assets.py → 部署
   ▼
embedded2/main/assets/xiaozhi/0/emote.bin  (出厂活动槽；1/ 备份槽仅 KEEP.md)
   │ 反向校验 (pack_rig.py --verify / verify_rig_pack.py 20/20)
   ▼
设备侧加载（xiaozhi-esp32-embedded2-api §1.1 Start）+ 服务端 data/xiaozhi/emote.bin 可选预置
```
- 工具只认**主题源目录**与**产出单文件**两个形态；中间不再派生任何精灵 `.bin`/`.rgb565`（F-5）。
- 产出文件名固定 `emote.bin`（部署面）；包内 theme_id（如 `cat.paopao.v1`）是角色/主题标识，与目录/文件名解耦。
- 跨平台一致性护栏（F-11）：三侧（Python 20/20 + TS validate.mjs + C test_rig_pack）共用同一组夹具与同一套结构校验规则，任一 rule 改动两侧同时生效。

## 3. 内部模块边界说明（C-3，非对外契约）

- `pngio.py`：零第三方依赖 PNG 解码（8bit / colortype 2|6 / 非隔行 → RGBA8888）——内部实现，随解码需求微调。
- `human_preview/src/engine/{schema,rig,render}.ts`：预览引擎自参考实现移植，与设备端 rig 同源；其源码同样受"零角色常量"扫描约束（同 AC-49 口径）。
- `vite.config.ts` 以 `publicDir = ../themes` 提供主题源目录、中间件 `/__themes` 主题列表接口——预览工程内部实现。
- 夹具与验证脚本（位于打包工具工程的 `tests/`）：`make_rig_fixtures.py`（合法 2 + 坏包 5 + 坏主题源 3）、`verify_rig_pack.py`（20/20）、`verify_rig_static.py`（7/7）、`check_bin.py` / `check_placement.py` / `diff_frames.py` / `qemu_repl_check.py` / `verify_mouth_lipsync.py`（真机像素对照，端口参数化 + 「面板未刷新 ⇒ INCONCLUSIVE」自保护）、`make_v18_fixtures.py`、`fixtures/`（N=1/8/16/24 合法包 + 5 坏包）——属 AC 判据组成部分，须在源处可追溯，非运行期临时文件。
