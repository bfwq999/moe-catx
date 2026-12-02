# 需求原文留档：20261105_sleep-download-base-from-push（睡眠主题资源下载基址来源纠正）

> 本文件是**原始需求原文**留档（不承载规格/设计/任务，规格见 `specs/specs/sleep/specify/`）。
> 需求 ID：`20261105_sleep-download-base-from-push`；创建：2026-11-05；来源：用户对 20261103 实现轮的纠偏回流。

## 原始需求原文（用户原话）

1. 纠偏（下载基址来源）：

   > 「@sleep_app.cc:84-90 主题资源下载基址不是固定的，是睡眠下发时传的」

   指向：实现轮在 `sleep_app.cc::Init()` 中由编译期 `CONFIG_OTA_URL` 推导固定 origin 并注入下载器
   （`DeriveSleepDownloadOrigin` / `SetOrigin`），而服务端睡眠资源地址是运行期由 `server.http_port` + `vision_explain`
   生成的绝对直链，与设备 `CONFIG_OTA_URL` 属两套独立配置，部署（改端口 / 换 host / 公网）时会分叉，设备会拉错地址。

## 需求要点归并（REQ 层）

- **REQ-1（下载基址来源）**：睡眠主题资源下载地址**不再由编译期 `CONFIG_OTA_URL` 推导固定 origin**，
  改为「睡眠下发时由服务端随 `self.sleep.start` 传入的绝对 URL（`theme_pack_url` 容器直链 + 可选 `list_url` 清单地址）作为权威」。
- **REQ-2（设备零拼装）**：设备端移除 `DeriveSleepDownloadOrigin`/`ThemePackUrl`/`ThemeListUrl`/`SetOrigin`/`ResolvePackUrl`
  拼装与 OTA 回落，下载一律走 `EnsureSceneFromUrl`（完整直链）。
- **REQ-3（协议增量）**：`self.sleep.start` 在保持 `url` 必填与应答不变的前提下**新增可选 `theme_pack_url` 与 `list_url` 字段**（旧服务端无副作用）。
- **REQ-4（不回归）**：动态发现（F-1 AC-9）、离线纯时钟兜底（F-1 AC-11）、推送热更新（F-5 AC-13）与既有
  `self.sleep.*` 协议、清单 / 下载路由路径保持兼容。

## 澄清/确认状态

- 三端（embedded2/server/mobile）同归本 sleep spec 管辖（用户明确：同项目，不拆模块级 spec）。
- 方案取向 B1（新增可选字段，保持 `url` 逐字不变）；无下发时纯时钟兜底、不保留 OTA 回落；基址不持久化；
  顺带修复 `SceneIdFromManifestUrl` 拒绝分支不可达（空串时 `UpdateThemeFromUrl` 直接拒，不静默回落默认场景）。
- 经用户 2026-11-05 「动手」授权按 B1 + 下发 list_url + 其余推荐执行。
