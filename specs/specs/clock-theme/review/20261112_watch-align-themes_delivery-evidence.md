# 20261112_watch-align-themes 交付证据快照（③ IMPLEMENT 阶段 C 归档，2026-11-13）

> tasks 本需求分节随交付清除，任务→AC→证据快照按 I-8.7 落此留档（任务历史查 git）。

| 任务 | AC/IT | 证据 |
| --- | --- | --- |
| T12 server 数据+pytest | AC-26 / AC-27 | `data/clock/index.json` 注册 cat-classic（经典款→monday）/cat-minimal（极简款→sunday）2 个 normal 包 + 各包 cover；`tests/test_clock_normal_packages.py` 3/3（真实 index.json + 容器存在性 + 解析分支）；既有 clock 回归（resolve 6/6、containers+contract 12/12）零新增失败 |
| T13 mobile 重写+单测 | AC-25 / AC-28 / AC-29 | `WatchScreen.tsx` 按 §2 契约重写（删屏内自绘头部、圆屏预览、两开关、包列表角标、应用+进度轮询+超时 banner）；`api.ts` 增 getClockProgress；新单测 14/14 |
| T14 IT-14 | AC-25 / AC-28 / AC-29 | `__tests__/watch/it/MoeCatWatchContractIT.test.tsx` 5/5（真装配全链、屏内零返回节点、轮询/超时/终态复位、24h 预览零请求）；测试类已回填 integration-test.md IP-8 |
| 契约文本修正 | — | progress 路由 query 形态 + list 双形状兼容，API-CHA-02 同批补记 mobile-api.md（路由零代码变更） |

全量：`pnpm test -- watch` 26/26、旧回归网 clock.test 8/8、tsc 基线 35 零新增；AC-25~29 带号 grep 全命中。设备端零改动、零 vp-config、零新 CLKP 构建。升级条件解除：AC-23「normal 包实例本期不做」已由本需求交付解除。
