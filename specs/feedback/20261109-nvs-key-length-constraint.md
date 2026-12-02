---
feedbackId: FB-20261109-nvs-key-length-constraint
captureStage: IMPLEMENT（缺陷排查回流）
triggerSource: 用户报障「AI 亮度调节失败」排查——设备端返回「亮度持久化失败，原亮度保持」
deviationType: 规范缺口（SPEC 设计份契约值不可行 + 测试替身不校验平台约束）
requirementId: 20261109 亮度调节失败与只读问题排查（screen-brightness / sleep 缺陷修复批）
component: specs/specs/screen-brightness, specs/specs/sleep
relatedSkills: specify
status: 待挑选
---

# 设计份钉底层存储键名时缺「平台键长约束」校验判据；host 桩存储不校验键长致单测网失效

## 期望 vs 实际

期望：设计份（data-model.md）把底层存储键名（如 NVS key）写进冻结契约时，键名应满足目标平台的硬约束——ESP-IDF NVS 键名上限 **15 字符**（`NVS_KEY_NAME_MAX_SIZE-1`）；宿主测试的存储替身应尽量复刻真实存储的约束面，使键名非法在单测期即暴露。

实际（2026-11-08~09 排查实证）：screen-brightness 与 sleep 共 **4 个 NVS 键超限**（`screen_brightness` 17、`sleep_theme_slot` 16、`sleep_brightness` 16、`sleep_auto_enter` 16）——真实设备上读写必败（读→静默回默认、写→「亮度持久化失败」/翻槽重启回 0/配置亮度与自动进入静默不持久），而 host 单测全绿：host 桩存储（测试替身）用普通 map 实现、不校验键长，非法键名在单测里畅通无阻。缺陷逃逸到用户侧（AI 屏亮度调节失败），由服务端日志 + QEMU flash 镜像离线解剖才定位。其中 `screen_brightness` 的键名是**spec data-model.md 冻结契约里钉死的**——设计份自身携带了不可行值；`sleep_theme_slot`/`sleep_brightness`/`sleep_auto_enter` 在 sleep 设计份/集成测试/-api 里同样被钉死。

## 根因归因

两层：① **specify 缺判据**——specify skill 的 data-model 写法细则没有「钉平台敏感常量（存储键名/分区名/端点字面量等）时必须对照平台硬约束校验可行性」的检查项；设计评审也无此问。② **测试替身保真度缺判据**——embedded2 AGENTS.md 的替身原则只说「打桩替身不真连」，没说「替身应复刻真实依赖的**约束面**（校验规则/错误码），否则该类缺陷必然穿透单测」。两处都是补一条判据即可让同类问题不再发生的规范可进化信号。

## 回流落点建议（候选，由用户挑选，AI 不擅自改 skill）

- `specify` skill 数据模型写法细则增检查项：设计份登记底层存储键名等平台敏感常量时，须标注并核对平台硬约束（NVS 键 ≤15 字符等），不可行值不得冻结入契约。
- `embedded2` 工程 AGENTS.md「单元测试规范·替身原则」增判据：存储类测试替身须复刻真实存储的约束校验（键长/类型/错误码），或在被测头文件对平台约束常量加 `static_assert`（本批已在 `screen_brightness.h`/`sleep_app.cc`/`sleep_themes.h` 就地落地 static_assert，可作为既成先例）。
