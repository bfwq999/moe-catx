# xiaozhi-server 说明文档

`xiaozhi-server` 是小智 ESP32 生态的核心语音交互后端服务，负责通过 WebSocket 与 ESP32 硬件设备进行实时语音交互，并串联 VAD、ASR、LLM、TTS、Memory、Intent 等能力链路，同时提供 OTA、视觉分析、表情包等 HTTP 接口。

- 语言/运行时：Python（推荐 3.10）
- 服务组成：WebSocket 服务器（设备交互）+ HTTP 服务器（OTA / 视觉 / 表情包等）
- 入口文件：`app.py`

---

## 一、目录结构

```
xiaozhi-server/
├── app.py                    # 入口：启动 WebSocket + HTTP + GC 管理器
├── config/
│   ├── config_loader.py      # 配置加载（本地合并 / 从 manager-api 读取）
│   ├── settings.py           # 配置校验
│   ├── manage_api_client.py  # 与 manager-api 通信客户端
│   └── logger.py             # loguru 日志初始化
├── core/
│   ├── websocket_server.py   # WebSocket 服务器，初始化各能力模块
│   ├── http_server.py        # HTTP 服务器（aiohttp）
│   ├── connection.py         # 单设备连接的会话与状态管理
│   ├── auth.py               # WebSocket 鉴权
│   ├── api/                  # HTTP 接口处理器
│   │   ├── ota_handler.py    # OTA 接口，下发 WebSocket 地址、固件下载
│   │   ├── vision_handler.py # 视觉分析接口 /mcp/vision/explain
│   │   └── emoji_handler.py  # 表情包下发/下载接口
│   ├── handle/               # 消息处理链路
│   │   ├── receiveAudioHandle.py  # 音频接收处理
│   │   ├── sendAudioHandle.py     # 音频下发
│   │   ├── textHandle.py / textMessage*.py  # 文本消息处理与分发
│   │   ├── intentHandler.py       # 意图处理
│   │   ├── abortHandle.py         # 打断处理
│   │   └── reportHandle.py        # 数据上报
│   ├── providers/            # 可插拔能力提供方
│   │   ├── vad/ asr/ llm/ tts/ vllm/
│   │   ├── memory/ intent/ tools/
│   └── utils/                # 通用工具（dialogue、prompt、opus 编码、缓存等）
├── plugins_func/             # 函数调用插件（function-calling）
│   ├── functions/            # 具体插件实现
│   ├── loadplugins.py        # 插件自动加载
│   └── register.py           # 插件注册
├── models/                   # 本地模型文件（VAD/ASR 等）
├── config.yaml               # 默认配置模板
├── docker-compose.yml        # 容器编排
└── requirements.txt          # Python 依赖
```

---

## 二、环境准备

- **Python**：推荐 3.10。
- **系统依赖**：需安装 `ffmpeg`（启动时会调用 `check_ffmpeg_installed()` 检查，缺失会报错）。
- **锁定依赖**（升级前需确认兼容性，详见 `requirements.txt` 注释）：
  - `torch==2.2.2` / `torchaudio==2.2.2`、`numpy==1.26.4`
  - `websockets==14.2`（受 `cozepy==0.20.0` 约束，勿升级至 15.x）

安装依赖：

```bash
pip install -r requirements.txt
```

---

## 三、配置说明

配置由「默认配置」与「本地自定义配置」合并而来，或从智控台（manager-api）远程读取：

- 默认配置：`config.yaml`（仓库自带模板，**请勿直接改用于运行**）
- 本地配置：`data/.config.yaml`（运行实际读取的文件，需自行创建）

```bash
mkdir -p data
cp config.yaml data/.config.yaml   # 然后按需修改
```

配置加载逻辑（见 `config/config_loader.py`）：

- 若 `data/.config.yaml` 中配置了 `manager-api.url`，则从智控台异步读取配置（`read_config_from_api` 模式）。
- 否则将 `config.yaml` 与 `data/.config.yaml` 合并使用。
- 配置会被缓存，并在加载时自动初始化所需目录。

> 注意：本地模式与智控台模式的配置不能混用。若 `data/.config.yaml` 同时包含 `selected_module`（本地）与 `manager-api`（远程）配置，`settings.py` 会报错提示。

### 能力模块选择

WebSocket 服务器启动时，根据配置的 `selected_module` 决定加载哪些能力（见 `core/websocket_server.py`）：

```
selected_module 中包含 VAD / ASR / LLM / Memory / Intent 关键字时，
分别初始化对应的 provider。
```

因此切换厂商/实现只需修改配置的 `selected_module`，无需改代码。

### 鉴权

- `server.auth.enabled` 控制是否开启 WebSocket 鉴权。
- 可通过 `server.auth.allowed_devices` 配置设备白名单。
- `auth_key` 优先级：`server.auth_key` > `manager-api.secret` > 自动生成（用于 JWT 认证，如视觉接口、OTA token）。

---

## 四、启动与端口

```bash
python app.py
```

启动后默认端口（可在配置中调整）：

| 服务 | 默认地址 | 说明 |
| --- | --- | --- |
| WebSocket | `ws://<ip>:8000/xiaozhi/v1/` | 设备语音交互（`server.port`） |
| HTTP | `http://<ip>:8003/` | OTA / 视觉 / 表情包（`server.http_port`） |

主要 HTTP 接口（见 `core/http_server.py`）：

- `GET/POST /xiaozhi/ota/`：OTA 接口（仅本地模式，用于下发 WebSocket 地址）
- `GET /xiaozhi/ota/download/{filename}`：固件下载（`data/bin/*.bin`）
- `GET/POST /mcp/vision/explain`：视觉分析接口
- `GET /xiaozhi/emoji/update/{emoji_id}`、`/xiaozhi/emoji/download/{emoji_id}`：表情包下发/下载

> WebSocket 地址是通信协议地址，请勿用浏览器访问。

### Docker 部署

模块内提供 `docker-compose.yml`；仓库根目录 `Dockerfile-server` 用于构建镜像。完整部署教程见仓库 `docs/Deployment.md` 与 `docs/Deployment_all.md`。

---

## 五、运行流程概览

1. `app.py` 加载配置、校验 ffmpeg、初始化 `auth_key`。
2. 启动全局 GC 管理器（默认每 5 分钟清理一次）。
3. 启动 `WebSocketServer`：按 `selected_module` 初始化 VAD/ASR/LLM/Intent/Memory 模块，监听设备连接。
4. 启动 `SimpleHttpServer`（aiohttp）：注册 OTA/视觉/表情包路由。
5. 设备通过 WebSocket 接入后，由 `ConnectionHandler` 管理单连接会话，`core/handle/` 中的处理器完成音频接收、ASR、意图识别、LLM 调用、TTS 合成与音频下发。

---

## 六、扩展开发

### 新增能力提供方（Provider）

在 `core/providers/<类别>/`（如 `asr/`、`llm/`、`tts/`）下新增实现文件，遵循同目录现有文件的基类/接口约定，再通过配置的 `selected_module` 启用。

### 新增函数调用插件

1. 在 `plugins_func/functions/` 下新增插件实现。
2. 通过 `plugins_func/register.py` 注册。
3. `plugins_func/loadplugins.py` 会自动加载。

### 开发约定

- **异步优先**：核心链路基于 `asyncio`，新增 IO 逻辑使用 `async/await`，避免阻塞事件循环。
- **日志**：统一使用 `config.logger.setup_logging()` 返回的 loguru logger，并 `logger.bind(tag=TAG)` 打标签。
- **敏感信息**：密钥、接口地址来自配置（`data/.config.yaml` 或 manager-api），不要硬编码或提交到仓库。

更多面向 AI 助手的约定见项目根的 [AGENTS.md](../AGENTS.md)。

---

## 七、常见问题

- **启动报 ffmpeg 未安装**：请先安装 `ffmpeg` 并确保其在 PATH 中。
- **找不到 `data/.config.yaml`**：需从 `config.yaml` 复制并重命名到 `data/.config.yaml`。
- **配置既有本地又有远程**：本地 `selected_module` 与 `manager-api` 配置不能混用，二选一。
- **浏览器打开 WebSocket 地址无响应**：属正常现象，WS 为设备通信协议地址，请勿用浏览器访问。

更多问题参见仓库 `docs/FAQ.md`。
