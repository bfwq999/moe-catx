# 需求台账：20261115_ambient-state-off（撤销氛围灯一级状态联动亮灯）

## 原始需求

用户纠正回流：撤销已交付需求 `20261106_split-device-settings`（ambient-light 组件批 B3）`DEC-5`「状态灯共存仲裁」中"空闲态显示氛围色 / 会话态让位 / 回空闲恢复氛围色"的语义。新口径：**氛围灯只跟表情走**——一级状态联动（会话态切换、启动恢复）触发的自动补发亮灯一律改为不亮 / 灭；表情色驱动与用户主动写入即时亮保持不变。

来源：2026-11-15 用户对 ambient-light 组件的纠正回流（推翻已冻结 `DEC-5` 的行为语义）。逐条澄清与决策见 `specs/specs/ambient-light/specify/checklists.md` 本需求分节（`A:` 待裁定）。

## 元信息

- 需求 ID：`20261115_ambient-state-off`
- 创建日期：2026-11-15
- 归属组件：`specs/specs/ambient-light`（主，纠正回流）
- 连带组件：`specs/specs/xiaozhi-service`（其 design §3.6 DEC-1 表情联动优先级含"空闲态回用户氛围色"，与本口径直接冲突——见 checklists CHK-4，待裁定）
- 落点子工程：`xiaozhi-esp32-embedded2`（固件侧氛围灯控制器）；服务端 / 移动端零改动
- 需求分支：`xiaozhi-esp32-ambient-light`（worktree `/home/leiyf/esp/xiaozhi-esp32-ambient-light`，基线 `master@3d4d960d`，已含 F-17 表情出口修复）
- 关联既有能力：`F-1` 氛围灯设置、AC-5 硬件生效、`DEC-5` 状态灯共存仲裁（本次撤销其空闲态显示 / 回空闲恢复语义）

## 范围与约束

- 仅改变"一级状态联动 → 氛围灯下发"的行为：会话态切换、启动恢复的自动补发亮灯改为不亮 / 灭。
- **保留**：表情色驱动（`PushEmotion` 会话态即时亮，含 F-17 `OnEmotionColorPushed` 出口）、用户主动写入即时亮（空闲态）、MCP 读写与持久化契约（数值口径零变更）。
- 不新增数据库表、不调用 vp-config、不改服务端与移动端、不改 MCP 工具名与消息类型。
- 需求分支处置：旧同名分支唯一未合并提交 `aa82c612`（仅 1 行文档回填 + 5 行 `static_assert`，无功能代码）已备份到 `refs/backup/ambient-light-pre-rebuild-20261115`，删除后从 master 重建；master 全程未改动。
