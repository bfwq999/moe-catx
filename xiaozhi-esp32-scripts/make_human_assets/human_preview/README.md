# 数字人主题预览器（human_preview）

直接预览 `../themes/` 下的主题源（PNG 部件 + `theme.json`），**不读打包产物**——
预览与打包共用同一份数据源，改完素材刷新即可见。

## 用法

```bash
cd xiaozhi-esp32-scripts/make_human_assets/human_preview
npm install        # 首次
npm run dev        # http://127.0.0.1:5176
```

页面顶部下拉框列出 `../themes/` 下所有主题目录（下划线开头的归档目录如
`_legacy/` 会被跳过），选中即加载该主题；URL 加 `?theme=<id>` 可直接定位。

## 命令

| 命令 | 作用 |
| --- | --- |
| `npm run dev` | 开发服务器（`vite`，端口 5176） |
| `npm run build` | 类型检查 + 构建 |
| `npm run typecheck` | `tsc --noEmit`（零错误为准入） |
| `npm run validate` | headless 校验**全部**主题（不依赖浏览器，CI 可跑） |

## 结构

```
human_preview/
├── index.html            入口（挂载 #app）
├── package.json          vite + typescript
├── vite.config.ts        publicDir=../themes（主题源即静态根）+ /__themes 列表接口
├── tsconfig.json
├── src/
│   ├── main.ts           页面：主题下拉 + 表情/指令/驱动器/参数 UI（全部按主题动态生成）
│   ├── style.css
│   └── engine/           渲染内核（自参考实现移植，零角色常量）
│       ├── schema.ts     theme.json 校验（错误/警告 + referencedImages）
│       ├── rig.ts        运行时：参数补间/表达式/动作/驱动器/命令
│       └── render.ts     合成器：部件树 + 仿射 + 遮罩裁剪/羽化 + follow 逐列
└── tests/validate.mjs    headless 校验入口（与打包侧同口径）
```

## 与设备端的关系

设备端 `xiaozhi-esp32-embedded2/main/digital_human/rig/` 是同源的 C 实现：
同一份 `theme.json`、同一套参数/部件/绑定语义、同一组夹具
（`specs/specs/digital-human/artifacts/fixtures/`，三侧各自校验）。差异点
（audio 选档的能量口径）记录在 `specs/specs/digital-human/plan/plan.md`（设计 §18.12 偏差回写）。

## 新增一个主题

1. 在 `../themes/<主题名>/` 放 PNG 部件与 `theme.json`（`meta.engine` 必须为
   `rig/v3`、`meta.version` 为 3）；
2. `npm run validate` 通过（引用集合须与目录里的 PNG 完全一致，多一张都不行）；
3. `cd .. && python3 make_human_assets.py --theme <主题名>` 打包并部署到设备活动槽。
