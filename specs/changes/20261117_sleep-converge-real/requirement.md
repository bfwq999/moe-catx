# 需求台账：20261117_sleep-converge-real

## 元信息

- 需求 ID：`20261117_sleep-converge-real`
- 名称：睡眠页主题/白噪音收敛到真实能力（去屏幕主题入口与子屏）
- 组件：`specs/specs/sleep`（既有聚合根，增量回流，不新建组件）
- 子工程：`xiaozhi-esp32-mobile`（仅移动端；server / embedded2 零改动）
- 提出时间：2026-11-17
- 状态：设计中（2026-11-17 进 SPEC，用户拍板按 A 收敛 + 删子屏）

## 用户原文（2026-11-17）

> - 不要屏幕主题入口，改成白噪声一样横向滚动
> - 切换主题后，设备端没变，是所有主题是一个背景？
> - 白噪声切换失败，切换后又跳回默认的。或者就没切换声音，是不是其它白噪声没有声音。

## 需求理解与判定

- 三条均为**用户实测后的体验纠正/求证**，非规范问题：
  - 第 ① 条是 UI 呈现纠正（去入口、主题区改横滚）——纯需求/设计取向。
  - 第 ②③ 条是既有实现行为与真实资源能力错配的求证——代码证据：设备端「主题包≡场景包」，服务端只登记 `rain`/`fireplace` 两个真实场景（各一份 `manifest.json` 与真实音源），UI 却给主题四档（`star/moon/minimal/breath`）、白噪音六档（rain/wave/forest/fire/cafe/purr）。`SLEEP_THEME_SCENE_MAP` 把前三档主题都映射成 `rain` ⇒「所有主题一个背景」属实；白噪音 `toRealSceneId` 把六档收敛成两场景后服务端推 `noise=rain|fireplace`，回填守卫把 forest/wave 覆盖成 rain、cafe/purr 覆盖成 fire ⇒「跳回默认」属实；其余四档无音源 ⇒「没有声音」属实。
  - 该错配在既有 spec 已有登记（F-8/AC-28 暂定映射、F-9/AC-11 两场景、`xiaozhi-esp32-mobile-ui.md:99` 只呈现两场景），属**执行偏差首例**（同类未达 ≥2 次），且纠正本身是需求/设计取舍——按 feedback skill §0 均不登记 feedback。
- 判定：**用户对已交付特性能力/范围口径的纠正**（档位数收敛 + 删除子屏），按 I-4.2「先文档后实现」回 `sleep` 聚合根五件套，实现走需求 worktree 分支 `xiaozhi-esp32-sleep`。

## 拍板记录

- 2026-11-17：AI 出方案预览并列两问，用户逐项拍板：
  - **范围取向 = A（收敛到真实能力）**：主题四档→两档、白噪音六档→两档，只保留有真实资源/场景的档位，所见即所得、不跳回；代价是可选数量变少。
  - **屏幕主题子屏 = 连入口一起删除**：彻底移除「屏幕主题」入口按钮与 `SleepTheme` 子屏及其路由/注册/文案/资源。
  - 夹带决定（方案预览已列、用户「推荐」批准）：档位标识直接采用真实场景 id `rain`/`fireplace`，取消 `SLEEP_THEME_SCENE_MAP` 与 `toRealSceneId` 映射（UI id 即请求体值即回填值，名实一致）；连带收敛 i18n 文案键、封面/缩略图资源与固化 4/6 档的单测/集成测试；服务端场景清单与固件主题包本轮不动。
- 用户回复「推荐」= 批准卡点1 落盘清单与方案预览全部推荐项。

## 范围

- 移动端睡眠页：`SleepThemeCard.tsx`（去「屏幕主题」胶囊、四档→两档、id 改真实场景值）、`SleepNoiseCard.tsx`（六档→两档、id 改真实场景值）、`state.ts`（档位合法集、`toRealSceneId`/`SLEEP_THEME_SCENE_MAP` 取消、回填归一简化）、`SleepScreen.tsx`（去 `onScreenTheme`）、`i18n` 文案键、`index.ts` 资源注册、`nav/registry.ts`（删 `SleepTheme` 路由）、`quickstart`/单测/IT 的 4/6 档口径。
- spec.md F-8 能力表 ③④/AC-7~12、AC-20/21、AC-28 收敛口径；`xiaozhi-esp32-mobile-ui.md`（§1/§3/§6 去子屏与档位）、`data-model.md` §7（档位合法集）、`integration-test.md`（IT-11 档位数断言）、`design.md`（回流节）、`checklists.md`、`loop-state.json`。
- 零端点、零分区形状、零 DDL 变更；server / embedded2 零改动；不新增第三方依赖。

## 未知项与假设

- U-1（CHK）：删除 `SleepTheme` 子屏后，`moecat-app` 三份屏数文档（22/23/24）是否同步回退——按连入口一起删除的口径应同步，列 CHK 待裁定。
- U-2（DEC）：档位两档取舍——主题取 `rain`/`fireplace`（对应星空冷色/呼吸暖光），白噪音取 `rain`/`fireplace`（雨声/壁炉），是否保留各自语义命名文案（如「星空」而非「rain」）由文案键决定，列 DEC 待裁定。
