# data-model.md — music-playback 数据与内存态（跨子工程共享口径）

> 本组件**零数据库表、零字典、零平台配置**（workspace 规则禁用 vp-config；本需求无任何 DDL，`sql/` 零改动）。本份承载：协议数据结构（信令字段与帧封装，跨仓共享口径）+ 服务端内存态 + 配置口径。
>
> **契约冻结：2026-11-12（`20261111_music-wakeup` SPEC 设计出口卡点通过）**。

## 1. 信令数据结构（跨仓共享契约 · 唯一定义处）

下行 JSON 信令（服务端 → 设备，随既有文本通道；旧平铺格式，设备端双模解析已兼容）：

| 信令 | 字段 | 类型 | 必填 | 取值/口径 |
| --- | --- | --- | --- | --- |
| 音乐起播 | `type` | string | 是 | `music_playback`（本组件专有类型，与睡眠音乐 `music` 类型互斥） |
| | `state` | string | 是 | `start` |
| | `track` | string | 是 | 曲目呈现名（文件名去扩展名，UTF-8 原样） |
| | `session_id` | string | 是 | 当前连接会话标识 |
| 音乐停止 | `type` | string | 是 | `music_playback` |
| | `state` | string | 是 | `stop` |
| | `reason` | string | 是 | `finished`（曲目播完）/ `interrupted`（打断或唤醒）/ `replaced`（替换点歌）/ `error`（起播失败清理） |

上行（设备 → 服务端）：**无新增消息类型**。打断/唤醒经既有唤醒受理信令（`listen` + `state=detect`，形态归 xiaozhi-service 契约）与既有打断信令（`abort`）承载；本组件不新增上行信令字段。

音频帧：v3 帧封装（`type|route|payload_size(2,BE)|payload`），本组件路由值 = `3`（睡眠音乐为 `2`，取值不冲突）；载荷为 Opus 包，帧长 60ms，与对话下行同参。

## 2. 配置口径（沿用既有，零新增键）

| 配置键 | 类型 | 默认 | 口径 |
| --- | --- | --- | --- |
| `plugins.play_music.music_dir` | string | `./music` | 曲库根目录（绝对化后扫描） |
| `plugins.play_music.music_ext` | list | `.mp3/.wav/.p3` | 曲库扩展名过滤 |
| `plugins.play_music.refresh_time` | int | `300`（代码默认 60，config.yaml 300） | 曲库缓存重扫周期（秒） |

- 判定：**沿用既有**（`play_music` 已消费上述键，本次零新增、零改名）；无菜单/视图/字典要素，不触发 vp-config。

## 3. 服务端内存态

| 态 | 生命周期 | 口径 |
| --- | --- | --- |
| 曲库缓存 | 连接级懒初始化 + 周期重扫 | 目录扫描结果与呈现名清单；沿用既有缓存结构（符号真源见 server-api §3） |
| 音乐泵实例 | 每连接至多 1 个活跃实例（替换式） | 持有解码子进程与编码器；触发器命中即终止并清理；连接关闭兜底停泵（对齐睡眠泵既有兜底形态） |
| 泵状态机 | `idle → pending（等待引导语清空）→ playing → stopped` | `pending` 期收到打断/替换即取消；`playing` 期触发器集合命中即停 |

## 4. 设备端内存态

| 态 | 生命周期 | 口径 |
| --- | --- | --- |
| 音乐播放二级态 | 起播信令进入 → 停止信令/断连退出 | 运行一级态下的二级业务态常量（取值续既有扩展区，真源 embedded2-api §1） |
| 音频汇队列 | 应用生命周期 | route-3 帧入队；输出门控（起播等待期静默 / 停止过渡期丢弃残余帧） |
| 路由订阅 | 进入态建立、退出态撤销 | 按路由值订阅音频帧与按类型订阅信令，退出时成对撤销 |

## 变更记录（本文件）

- 20261111_music-wakeup 新建：信令字段表（`music_playback` start/stop + reason 枚举）、路由值 3、配置沿用判定（零新增键）、服务端/设备端内存态（DM-CHA-01，关联 AC-1~AC-14）
