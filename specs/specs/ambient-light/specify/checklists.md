# 确认区：ambient-light

> 同文件按需求 ID 分节承载 `CHK`（需求澄清）与 `DEC`（设计决策）。每条附 AI 推荐 + 取舍，`A:` 由人填写；答复后结论回写对应清单与设计、该条即删，分节删空则移除。

> 门禁：SPEC 设计出口卡点前，本需求分节所有 CHK/DEC 均勾 [x]、答复已回写相关清单与设计、且分节已删除。

> 历史项已全部闭环并回写（20261106_split-device-settings：CHK-3/CHK-4、DEC-3~DEC-6 全按推荐答复，契约冻结批 B3 → frozen，2026-11-07；20261115_ambient-state-off：CHK-1~4 / DEC-1 共 5 条按用户「全部按推荐」裁定——CHK-1=A 切出主动下发 `(0,0,0)` 灭灯 + 启动不 push、CHK-2 会话态写入暂缓标注不补发、CHK-3 清理 `ClearEmotion` 死代码、CHK-4 连带同步 `xiaozhi-service` design §3.6、DEC-1 保留进会话补发表情色——结论已回写 spec.md / design.md / api.md / integration-test.md，本分节已删空移除，契约冻结 2026-11-15；20261122_user-brightness-two-dimensions：用户澄清**亮灭与亮度两独立维度**——亮灭由 chat 是否激活决定（表情色驱动口径不变）、氛围灯写入只更新亮度幅值系数不参与亮灭不触发点灯（废止 CHK-2 的"会话态写入暂缓标注不补发"，`kHeldForStatus` / `pending_` 链整体废止，新增 `kNotLit`="not-lit"），表情联动色按用户亮度幅值等比缩放（亮度恒跟随用户设定）——经用户拍板裁定（原话要点：亮灭由 chat 决定、氛围灯只管亮度、亮度按我设置的来），结论已回写 spec.md（`F-CHA-10`）/ design.md（`D-CHA-10`）/ api.md（`API-CHA-10`）/ integration-test.md（`TC-CHA-10`），quickstart.md 零改动核对，本分节无新增 CHK/DEC，契约冻结 2026-11-22；历史查 git）。

> 当前无历史未答复的 CHK / DEC 条目。
