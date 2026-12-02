# 确认区（CHK 澄清 + DEC 决策）：wifi-provisioning（WiFi 配网模式）

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。

（暂无待澄清/待决策分节。历史澄清与决策已全部闭环并回写：20261020_wifi-provisioning 迁移对齐轮 DEC-1~DEC-3（AC-31「退出配网不自伤断网」判据按现码与跨组件证据对齐判已落地——板级只切模式 + 框架自愈时序 + Exit 幂等安全网，冲突处置记偏差⑲⑳㉗；`CONFIG_BOARD_QEMU_PROVISIONING` 入库取值差异判为配置态差异非实现缺失、是否恢复 `=y` 转 tasks V3 人工裁定、偏差㉘；5 处 AC 判据字面锚点换代只换锚不改语义、锚点单一归宿化入 quickstart，旧字面降历史留档，偏差㉓~㉖㉚）与 20261020 迁移轮无待澄清项（AC-1~32 原号全保留、新增 AC-33~37，未引入新能力未删减 REQ/AC）。历史十五轮决策（2026-09-17~21，全部用户拍板回写）：配网服务承载上提框架（round 6，偏差⑭）、关 AP 必须切模式 + 自愈上移框架 + 时序前置（round 14）、重连与失败判定归框架 + `kNetworkDown` 结构化 reason（round 10，偏差⑱）、配置页不整页刷新 + `GET /status` 局部轮询（round 8/9，偏差⑯⑰）、QEMU 完整模拟配网 + 可配置开关（round 2/4，偏差⑦⑧⑨）、真机恒 APSTA 才能扫描 + `sta_configured_` 守卫（round 7，偏差⑮）、板级宏判据必须核构建产物配置头（round 4 漏检教训，偏差⑪，已固化验收原则）。过程看 git 与 `specs/changes/20261020_wifi-provisioning/`（台账为收口轮补建）与 `specs/changes/20261025_skip-provision-unsupported/`。）
