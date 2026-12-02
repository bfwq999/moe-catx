# AGENTS.md

本文件用于指导 AI 编码助手（Agent）在本工程中工作。适用范围为 `main/xiaozhi-server`（小智 ESP32 的 Python 语音交互服务端）。

## 项目概览

`xiaozhi-server` 是小智 ESP32 生态的核心后端服务，负责与 ESP32 硬件设备通过 WebSocket 进行实时语音交互，并串联 VAD、ASR、LLM、TTS、Memory、Intent 等能力链路。

- 语言/运行时：Python（推荐 3.10）
- 通信：WebSocket（设备交互）+ HTTP（OTA、视觉分析、MCP 等接口）
- 入口文件：`app.py`
- 配置来源：本地 `data/.config.yaml` 或从 manager-api 远程读取（`read_config_from_api`）

> 本工程是整个仓库的一部分。仓库其他模块：
> - `main/manager-api`：Java（Spring Boot）管理后端
> - `main/manager-web`：Vue 管理控制台
> - `main/manager-mobile`：移动端
> - `main/digital-human`：数字人模块
> 除非任务明确要求，否则只在 `xiaozhi-server` 目录内改动。

## 目录结构

```
xiaozhi-server/
├── app.py                  # 服务入口：启动 WebSocket + HTTP + GC 管理器
├── config/                 # 配置加载与日志
│   ├── config_loader.py    # 配置读取（本地/远程）
│   ├── settings.py         # 配置校验
│   └── logger.py           # loguru 日志初始化
├── core/
│   ├── websocket_server.py # WebSocket 服务器
│   ├── http_server.py      # HTTP 服务器（aiohttp）
│   ├── connection.py       # 单设备连接的会话与状态管理
│   ├── auth.py             # 鉴权
│   ├── api/                # HTTP 接口处理器（ota / vision / emoji ...）
│   ├── handle/             # 消息处理链路（音频接收、文本处理、意图、上报等）
│   ├── providers/          # 可插拔能力提供方
│   │   ├── asr/  llm/  tts/  vad/  vllm/
│   │   ├── memory/  intent/  tools/
│   └── utils/              # 通用工具（dialogue、prompt、opus 编码、缓存等）
├── sql/
│   ├── migrations/         # Flyway 风格纯 SQL 迁移脚本（V<序号>__<描述>.sql，前向-only）
│   └── schema.sql          # 数据库表设计最终态快照（需与迁移链手工保持同步）
├── plugins_func/           # 函数调用插件（function-calling）
│   ├── functions/          # 具体插件实现
│   ├── loadplugins.py      # 插件自动加载
│   └── register.py         # 插件注册
├── models/                 # 本地模型文件（VAD/ASR 等）
├── config.yaml             # 默认配置模板（勿直接改用于运行，运行用 data/.config.yaml）
└── requirements.txt        # Python 依赖
```

## 环境与运行

- 推荐 Python 3.10。部分依赖版本被锁定（见 `requirements.txt` 注释），升级前需确认兼容性：
  - `torch/torchaudio==2.2.2`、`numpy==1.26.4`
  - `websockets==14.2`（受 `cozepy==0.20.0` 约束，勿升级到 15.x）
- 系统依赖：需安装 `ffmpeg`（启动时会调用 `check_ffmpeg_installed()` 检查）。

### 初始化
创建python环境：
```bash
conda create -n esp python=3.10
```

安装依赖：
```bash
pip install -r requirements.txt
```

配置：
```bash
# 首次运行需准备本地配置文件
mkdir -p data
cp config.yaml data/.config.yaml   # 然后按需修改；或配置 read_config_from_api 从 manager-api 读取
```

### 运行

启动：
```bash
conda activate esp
python app.py
```

启动后默认端口（可在配置中调整）：
- WebSocket：`ws://<ip>:8000/xiaozhi/v1/`
- HTTP：`http://<ip>:8003/`（OTA、`/mcp/vision/explain` 等）

Docker：仓库根目录提供 `Dockerfile-server` 与 `docker-compose.yml` / `docker-compose_all.yml`，可用于容器化部署。

### 测试与验证隔离（自起服务，硬约束）

凡为验证自行启动本服务（含补测试、联调、端到端脚本），须遵守（流程门禁详见 implement skill「隔离验证门禁」）：

- 改动（含补测试）在独立 `git worktree` 分支内进行，不污染主工作区未提交状态；
- 端口避开常驻 **8000**（WebSocket）/ **8003**（HTTP）；dev 验证脚本默认 **8013**（`scripts/dev_app_server.py`，可用 `MOECAT_DEV_PORT` 环境变量覆盖），自起服务优先用系统分配空闲端口；
- **单元测试端口纪律（硬）**：单元测试（pytest 等）若监听端口 / 起本地 server / 连网交互（如起 WebSocket server 模拟对端、HTTP mock），**严禁**占用系统默认服务端口——`8000`（WebSocket）/ `8003`（HTTP）/ `8013`（dev 验证端口，防与正在运行的 dev 服务冲突）；必须自行指定其它空闲端口，**优先由系统动态分配**（`bind 0` 让内核选定空闲端口再读回），其次落测试专用高位段（如 `18080`–`19099`），测毕必须释放（退出/析构关闭）。硬编码固定默认端口致与常驻服务或并发测试抢端口冲突的，视为规范违反。与 `xiaozhi-esp32-embedded2` 端同类纪律口径一致。
- 数据库用**干净临时库**（如 `/tmp/<场景>.db` 独立文件或内存配置），**严禁读写运行中的 `data/xiaozhi.db`**（防污染数据与文件锁冲突）；
- 验证结束自动清理进程与临时文件，不把启动/执行动作推回用户。

## 关键约定

- **异步优先**：核心链路基于 `asyncio`（WebSocket、HTTP、TTS/ASR 调用）。新增 IO 逻辑应使用 `async/await`，避免阻塞事件循环。
- **配置驱动**：能力选择通过配置的 `selected_module` 决定加载哪个 provider；不要在代码中硬编码具体厂商。
- **Provider 可插拔**：新增 ASR/LLM/TTS/Memory/Intent 等能力时，在 `core/providers/<类别>/` 下新增实现，并遵循同类现有文件的基类/接口约定。
- **插件机制**：函数调用能力放在 `plugins_func/functions/`，通过 `register.py` 注册、`loadplugins.py` 自动加载。
- **日志**：统一使用 `config.logger.setup_logging()` 返回的 loguru logger，并通过 `logger.bind(tag=TAG)` 打标签。
- **数据库 schema 演进（Flyway 风格纯 SQL 迁移，强制）**：表结构以 `core/user/models.py`（ORM）为运行时事实源，演进以 `sql/migrations/V<yyyymmddHHMMSS>__<描述>.sql`（纯 SQL，SQLite 方言；版本号=创建时间戳，天然按时间排序）为演进事实源；由内置 `core/db_migrate.py` 执行，无第三方迁移依赖。
  - 新增/修改表结构：改 `models.py` 后**手写**新迁移文件（文件名取当前时间戳，如 `V20260908103000__add_xxx.sql`；当前基线为 `V20260908200824__init_schema.sql` 最终态）；启动时 `init_db` 自动应用，也可 `python -m core.db_migrate` 手动触发并查看状态。应用记录存库内 `schema_migrations` 表。
  - **禁止**代码里手工执行 `CREATE TABLE` / `ALTER TABLE`（禁止恢复 `create_all`/手工 ALTER 补列的老路）。
  - **禁止修改已应用过的迁移文件**（按版本号判定，改动不会再生效）；迁移为**前向-only**（无 down，回退=写新迁移）。
  - `sql/schema.sql` 是最终态快照，需与迁移链**手工保持同步**（不再由工具生成）。
  - 迁移 SQL 为 SQLite 方言；切换 MySQL 时迁移脚本需按数据库方言扩展（如 vendor 目录），当前未做。
- **数据库命名规范**：
  - **表名以 `t_` 开头**，小写下划线分隔（如 `t_users`、`t_devices`、`t_alarms`）；基线 `V20260908200824__init_schema.sql` 即为该命名。
  - **字段名不得使用 MySQL 保留字/关键字**（如 `order`、`desc`、`group`、`key`、`repeat` 等），也不要依赖反引号转义——业务语义撞名时改用语义等价词（如 `repeat` → `repeat_mask`）。
  - 新增表/字段前先对照 [MySQL 关键字与保留字列表](https://dev.mysql.com/doc/refman/8.0/en/keywords.html) 定名；命名变更须同步 `models.py`、SQL 迁移脚本、`sql/schema.sql` 三处。
  - MySQL 保留字问题已在基线中解决：`repeat` → `repeat_mask`、`label` → `remark`（仅列名变更，对外 REST/MCP 字段键 "repeat"/"label" 不变）。
- **敏感信息**：密钥/接口地址来自配置（`data/.config.yaml` 或 manager-api），不要写入代码或提交到仓库。

## 编码规范

- 遵循 PEP 8，函数与变量使用小写下划线命名，类名使用大驼峰。
- 保持与现有文件风格一致（同目录内相邻文件是最好的参考）。
- 修改现有大文件时，优先做小范围的精准编辑，避免整体重写或大规模重构。
- 新增代码需补齐必要的 import 和依赖，保证可直接运行。

## 修改注意事项

- 不要提交或改动运行期敏感文件：`data/.config.yaml`。
- 不要将本地模型二进制、`.pyc`、临时文件纳入改动。
- `.codebuddy/` 为项目数据目录，请勿删除。
- 涉及跨模块（如 manager-api Java 端）的改动前，先确认任务范围是否允许。

## 单元测试规范（验证纪律）

> 依据项目宪法 `.speckit/constitution.md` §4.1「测试方法公共纪律」。三层最低集：① 纯逻辑层（宿主机）② 目标环境层（真实跑起来的服务与链路）③ 验收层（端到端 + 人工 UAT）。本工程的详细跑法写在本节。

### 分层与跑法

| 层 | 位置 / 命令 | 覆盖什么 |
| --- | --- | --- |
| L1 纯逻辑 | `tests/` 下按被测对象建 `test_*.py`（`pytest.ini` 已设 `asyncio_mode=auto`、`testpaths=tests`）；单文件跑 `pytest tests/test_xxx.py -v`，全量跑 `pytest tests -v` | 无外部 IO 依赖的逻辑：参数与报文解析、工具注册映射、配置合并、消息编排、意图判定等 |
| L2 目标环境 | 必须真实跑起来才成立的行为：WebSocket 会话与鉴权、HTTP 接口、provider 装配、迁移脚本实跑（`python -m core.db_migrate`） | 异步链路、连接生命周期、真实落库、迁移前后兼容 |
| L3 结构与配置一致性 | 迁移脚本（`sql/migrations/`）↔ `core/user/models.py` ↔ `sql/schema.sql` 三处对照；SQL 方言是否为 SQLite | 防三方漂移与方言不兼容（口径见「关键约定」数据库章节） |

### 纪律

- **环境准备**：用 Python 3.10 环境（本机为 conda 环境 `esp`，见「环境与运行」）；测试依赖 `pytest` 与 `pytest-asyncio` 不在 `requirements.txt` 内，需单独安装；`ffmpeg` 为启动期依赖，跑 L2 前确认已装。
- **夹具与替身**：`tests/conftest.py` 已把工程根插入 `sys.path`（用例可直接 `import core.*`）并提供数据库夹具（临时文件 SQLite，比内存库更贴近生产且线程安全）；新增需库表的用例复用该夹具，不要另造与生产方言不同的替身库。
- **外部依赖必须替身**：ASR / LLM / TTS 等 provider 与外部 HTTP 调用在 L1 用 fixture 或 stub 替身，不真连外部服务、不写入真实凭据；L2 确需真实 provider 时用本地测试配置与最轻量模型。**测试数据与凭据严禁使用生产数据**（呼应宪法 §5）。
- **环境不可达**：外部服务或第三方模型不可达时记 `SKIPPED` 并写明不可达对象与原因，**不判 FAIL、不伪造 PASS、不用近似模拟冒充真实链路结论**（宪法 §4、§4.1）。
- **断言证据说话**：断言指向行为结果（返回值、落库内容、连接状态迁移、回执字段），不以"日志里出现某行"当通过证据。
- **缺陷驱动补测（最高优先级之一）**：凡用户侧 / 线上暴露的 bug，**一律视为"对应场景的单测缺失或断言过松"**——修复实现代码的同时，**必须**更正或新增一条能精确复现该 bug 的自动化测试（Python 走 `pytest`），把触发条件锁死在用例里，确保回归不再漏出。要求：① 用例须执行**真实代码**（将逻辑抽成可独立测的纯函数/单元再测），禁止为凑绿伪造通过；② 用例要同时证明"旧实现为何出错、新实现为何正确"；③ **无新增/修正测试的修复不予合入**——不靠人工验证替代。
- **端口纪律（硬）**：凡涉及监听端口 / 起本地 server / 连网交互的单元测试，须遵守「测试与验证隔离 · 单元测试端口纪律（硬）」，禁止占用系统默认端口（`8000`/`8003`/`8013`），必须自行指定其它空闲端口（优先 `bind 0` 动态分配，其次测试专用高位段）。
- **门禁**：本仓暂无独立 CI；按改动范围跑对应层，全绿方判 AC 通过；**禁止以任何手动操作替代上述 pytest 命令**。
