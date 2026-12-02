# AGENTS.md — xiaozhi-esp32-event-xiaozhi（工作空间根）

> 工程定位：本目录是多子工程工作空间容器，包含 `xiaozhi-esp32-embedded`、`xiaozhi-esp32-embedded2`、`xiaozhi-esp32-server`、`xiaozhi-esp32-mobile`、`xiaozhi-esp32-scripts` 等子工程。各子工程有独立的 `AGENTS.md`（工程结构/分层/技术栈/关键约定），本文件定义**仓库布局总纲 + 跨子工程的通用开发与测试规范**。

## 工程规则：环境入口（`specs-loop-engineering.mdc` 生效副本 · 强制）

> 本节是 `.zcode/rules/specs-loop-engineering.mdc` 的生效副本：该 rules 目录在本工具链下**不加载**（实证未进入 AI 会话上下文），后续环境/入口规则的增改一律落本节，不写 `.zcode/rules/`。

### 1. 进入开发前先读工作流总纲（强制入口）

任何 ① constitution / ② SPEC / ③ IMPLEMENT / ④ 代码审核 / ⑤ 用户验收测试 节点，或任何落到改仓库内代码/资源/配置的动作，**开始前必须先调用 skill：`constitution`** 读其 **Part I 工作流总纲**（顺序铁律、用户纠偏回流、先质疑设计、元纪律、过程文档自洽、设计前置门禁、适用范围豁免判定、基础设施优先复用第三方、复杂特性分批/委派、AC 真实性、三条铁律与关键卡点、自检清单等跨阶段纪律），并按其"设计前置门禁（Part I-5）"再读目标工程 `AGENTS.md`（工程事实）。**未读总纲产出的设计/代码无效。**

### 2. 本工程工程标识与结构（项目相关）

- 本工程工作空间：多个子工程散落在同一打开根下（ESP32 固件、Python 服务端、RN 移动端、工具脚本），由 IDE / VSCode 多根工作空间聚合。
- 宿主工程（业务端 specs 锚点所在仓）：`xiaozhi-esp32-event`（类型：**后端/固件，含 Python 服务端 + RN 移动端**）；宿主工程目录为工程根 `./`。
- 成员工程路径清单与各工程结构/分层约定：见下文「仓库布局」与各工程根目录 `AGENTS.md`（AI 进入某工程首读）——成员清单以「仓库布局」为唯一真源，本节不重复列表（防双写漂移）。

### 3. 生成 / 修改 spec 的落盘规则（先判工程，再写对应 specs）

- **两步走**：① 新建或修改任何 spec 前，先判断本需求属于**哪个工程组**（见下）；② 把 spec 产物（`specify/tasks` 及 `changes/` 台账）写入**该工程组对应的 `specs/` 目录**，不同工程组的 specs 互不混放。
- **本工程组（`xiaozhi-esp32-event`）的 specs 目录**：`./specs`（工程根下）。
- specs 目录内部的抽象结构规范见 constitution Part I-6「Spec 落盘位置」；生成的 spec 属项目产物，只落对应工程组 specs 目录，不混入 skills 目录下的项目无关规范（skills 属 AI 工具能力目录，非项目产物）。
- 本工程 specs **是否按业务域分子目录**：**否**——组件直接落 `specs/specs/<功能组件ID>/`。（本项目为单组业务应用，embedded2/server/mobile 共用同一套 specs，无需按业务域切分。）

### 4. 工程分组与各组 specs 位置

| 工程组 | 成员工程 | 角色 | 该组 specs 位置 | 按业务域分层 |
|---|---|---|---|---|
| 业务应用组 | `xiaozhi-esp32-embedded2`、`xiaozhi-esp32-server`、`xiaozhi-esp32-mobile` | 业务 | `./specs` | 否 |

- **无 specs、不写 spec 的工程**：`xiaozhi-esp32-scripts`（工具脚本，不维护 spec）、`vp-speckit`（规范源包，非目标，不维护 spec）。
- **本工程角色**：`xiaozhi-esp32-event`（打开根即宿主工程）属 **业务**（承载主业务应用：ESP32 固件 + Python 服务端 + RN 移动端）。
- **跨仓需求回流**（通用纪律见 constitution Part I-8.5）：业务端需求若需改某**底座**工程的能力/契约，**不在业务工程 specify/tasks 里直接改底座**，须**单独向该底座工程提一条需求**、由它在自己的 specs 体系内独立进化发版；业务侧仅登记"依赖底座 <能力/版本>"、就绪后对接。（本项目各成员工程同属一个打开根、共用一套 specs，无独立底座仓；跨仓回流主要适用于对接外部 VP 平台底座。）

## 仓库布局

> 本仓库根目录 `xiaozhi-esp32-event-xiaozhi/` 只是一个**多子工程的工作空间容器**，本身**不是**任何可编译的工程（根目录没有 `CMakeLists.txt`、没有 `sdkconfig`）。

三个官方子工程各自是**独立工程**，分别位于自己的子目录：

- `xiaozhi-esp32-embedded/` —— ESP32 固件工程（有 `CMakeLists.txt`、`main/`、`sdkconfig*`），基于 ESP-IDF 构建。**这才是真正的固件工程目录**，所有固件相关的编译/烧录/配置命令都必须 `cd` 到本目录执行。
- `xiaozhi-esp32-mobile/` —— 移动端应用（React Native）。
- `xiaozhi-esp32-server/` —— 后端服务（Python，含智能体、用户服务）。

> 注意：不要把仓库根目录当成固件工程来跑 `idf.py`。固件任务的工程根永远是 `xiaozhi-esp32-embedded/`。
> 另：`neko-app/` 不属于上述三个官方子工程，是独立的 Web 面板。

### 子工程一览

- `xiaozhi-esp32-embedded`  终端，嵌入式应用，部署在 esp32 硬件上（ESP-IDF 固件工程，**老工程**）
- `xiaozhi-esp32-embedded2` 终端固件的**重构工程**（ESP-IDF v6.0.2 / esp32s3，三层：`components/framework/` → `components/board_<x>/` → `main/`），与老工程互不干扰；其 spec 落**根 `specs/`**
- `xiaozhi-esp32-mobile`    移动端应用
- `xiaozhi-esp32-server`    服务端，后端服务，包含智能体、用户服务

> **两个固件工程并存**：老工程 `xiaozhi-esp32-embedded` 与重构工程 `xiaozhi-esp32-embedded2` 同为独立 ESP-IDF 工程，命令都必须在各自目录内执行。判归属时**先看路径前缀**（`embedded/` vs `embedded2/`），二者代码/规范/spec 均不同源，不可互相套用。

### 归属判定（按任务文件路径选读）

- 根工程 / 整体结构 / 子工程划分 / 未明确指向某一子工程 → 本文件（仓库布局总纲）
- `xiaozhi-esp32-embedded/**`（固件、板级、QEMU、烧录、ESP-IDF） → `xiaozhi-esp32-embedded/AGENTS.md`
- `xiaozhi-esp32-server/**`（后端、智能体、用户服务、Python） → `xiaozhi-esp32-server/AGENTS.md`
- `xiaozhi-esp32-mobile/**`（移动端、React Native） → 该子工程当前无独立 AGENTS.md，回退本文件
- 跨子工程 → 同时读所有相关子工程约束，以本文件仓库布局划分为基础

### 临时分支工程（并行开发）约定

为了能够并行开发，有时会基于 `xiaozhi-esp32-embedded` 建立一些 `xiaozhi-esp32-embedded_xxx` 形式的临时工程（例如 `xiaozhi-esp32-embedded_dev`、`xiaozhi-esp32-embedded_test` 等）。这些 `xiaozhi-esp32-embedded_xxx` 目录与 `xiaozhi-esp32-embedded/` 性质相同，都是独立的 ESP-IDF 固件工程副本，所有固件相关的编译/烧录/配置命令都应在对应目录内执行，不要误用仓库根目录或互相混淆。

当用户要求创建临时分支工程进行开发时，应使用 `git worktree` 命令来建立，例如：`git worktree add ../xiaozhi-esp32-embedded_alarm -b alarm`（在 `xiaozhi-esp32-embedded/` 目录内执行），即新建 `xiaozhi-esp32-embedded_<topic>` 目录并基于 `<topic>` 分支创建 worktree，避免直接复制目录导致 git 历史割裂。

### 需求 worktree 分支命名规范（SPEC 流程）

> 与上方「临时分支工程」不同：下方约定专指 **constitution I-7 的 SPEC 需求 worktree 分支**（进入 SPEC、用户拍板后即建的需求开发分支，全部 SPEC 文档增量与后续实现/测试均在该 worktree 内），不是并行沙箱工程。

- **分支名口径（强制）**：需求 worktree 分支按本项目既定惯例命名为 `xiaozhi-esp32-{组件spec名}`，其中 `{组件spec名}` 取**受影响主组件**在 `specs/specs/` 下的目录名（如 `moecat-home` → `xiaozhi-esp32-moecat-home`；跨组件需求取主组件 spec 名）。
- **worktree 位置与目录同名（强制）**：在**仓库根 `xiaozhi-esp32/` 目录内**执行 `git worktree add ../xiaozhi-esp32-{组件spec名} -b xiaozhi-esp32-{组件spec名}`——`../` 指向仓库根父目录，使 worktree 置于 `/home/leiyf/esp/xiaozhi-esp32-{组件spec名}`，与仓库根**平级、在仓库根之外**；**严禁**塞入 `.tag/`、仓库根子目录或任何自造路径（既有先例 `xiaozhi-esp32-event`、`xiaozhi-esp32-event-xiaozhi`、`xiaozhi-esp32-moe`、`xiaozhi-esp32-xiaozhi-service` 均如此）。
- **禁止自造后缀（强制）**：分支名 / worktree 目录名恒为 `xiaozhi-esp32-{组件spec名}`，**不得**追加需求 ID 日期、序号或其他后缀（呼应 FB-20261110-worktree-branch-naming）。
- **同名已存在时的处置（强制，呼应 FB-20261114-worktree-occupied / FB-20261110）**：
  - 同名分支/worktree 已存在且已合并（`loop-state.json` 的 `codeLocation.state=merged`，无在途文件）：用 `git worktree add ../xiaozhi-esp32-{组件spec名} xiaozhi-esp32-{组件spec名}`（**不带 `-b`**）复用既有分支/worktree，spec 增量直接落该 worktree，不新建。
  - 同名 worktree 已存在但含**非本需求**未提交文件（被其他在途需求占用）：AI **不得**自行另建新分支/worktree；必须停下**呈报占用现状**（在途需求清单 + 脏文件），由用户裁定「复用共用（追加式编辑、loop-state 并行合并）/ 排队等交付 / 新建带需求后缀」后执行。
- **与 constitution I-7 的关系**：I-7 只规定「分支名按各工程既定惯例 + 必须以 git worktree 方式创建」，并把本项目惯例指向本节；**本节即本项目分支名口径的唯一判据**——取组件 spec 名、而非需求 ID，AI 建需求分支时**必须**用本口径。
- **读取前 skills 同物核对（强制）**：AI 读取总纲 / 节点 `SKILL.md` 前，须确认所读文件是规范源包经直链挂到打开根工具目录的那一份（非实体副本、文本无漂移）；发现漂移先按 `初始化指南.md`「重新同步 skills」重跑同步并校验 `bad=0` 再继续，旧副本文本不作数。

## 开发与测试规范

### 测试端口纪律（最高优先级，禁止占用用户端口）

- **QEMU**：用户运行时 QEMU 固定使用 **5555（console/monitor）** 与 **5557（REPL/UART1）** 两个端口。AI 自行启动 QEMU 做验证/复现时，**严禁使用 5555 与 5557**（会冲突导致"启动不了/无输出"假象），必须改用其它空闲端口（如 5590–5599 段，或 5595/5597 等），且 `-serial tcp::<port>` 的端口同样避开 5555/5557。
- **服务端 / 移动端测试服务**：用户常驻端口包括 **8000（server WS）/ 8003（server HTTP）/ 8013（dev app server，`scripts/dev_app_server.py`）/ 8081（Metro / Web dev）** 等。AI 自行启动测试 / 验证服务时**同样严禁占用上述默认端口**：优先由系统分配空闲端口（`port=0` 等），显式指定时用专用高位段，且联动核对配置/代码里所有指向该服务的地址；验证结束自行清理自启进程与临时文件，**不把启动/重启动作写进「下一步」推回用户**——用户常驻服务在跑就另起独立端口做自己的临时验证，不碰用户进程。

### 不绕开约束

QEMU 参数只看 `.vscode/settings.json` 的 `idf.qemuExtraArgs`；不手动拼镜像、不抢用户端口。

### 测试强制

实现阶段须落地≥1 项自动判定验证：

- 固件：`idf.py build` + QEMU/真机
- server：pytest
- mobile：lint/类型检查
