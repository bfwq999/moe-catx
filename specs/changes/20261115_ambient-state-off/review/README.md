# 交付证据快照：20261115_ambient-state-off（③ IMPLEMENT，2026-11-15）

## 验证结果（本次实跑）

| 项 | 结果 | 证据 |
| --- | --- | --- |
| ambient_light 统一入口（含 IT-2 首次接入） | **4/4 全绿** | `20261115_ambient_light.ctest.log` |
| host 全量对账 | 22 模块：20 绿；`20261115_host_full.log` 尾部汇总（统一入口 EXIT=1 由既有失败如实返回） | `20261115_host_full.log` |
| `idf.py -B build/moe build` | **EXIT=0** | 统一入口 stdout（未留存完整日志，构建产物在 `build/moe/`） |

## 失败对账（均非本轮引入）

- `clock`：基线（master 主 worktree）复现一致失败——既有。
- `digital_human`：基线通过、本 worktree 失败。根因＝git 内 `DH_THEME_BIN` 打包产物与 `theme.json` 源版本错位（源 189424 B vs 产物 json_size 200265 B），主 worktree 靠本地未提交产物通过——既有仓库问题，与本需求无关，不在本轮修复范围。
- `mcp/digital_human/music_playback/sleep` 编译失败（首跑）：根因＝需求 worktree 缺 gitignored `managed_components`（已补符号链接 `ln -s` 指主 worktree），非代码缺陷。

## 顺带修复的既有缺陷

`test_ambient_light_light_it` 批 B3 交付时缺 `add_test`（IT-2 从未进统一入口统计）——T20 轮补接线，本轮起 IT-2 纳入 ctest。

## 红阶段取证（TDD）

测试先行改写后、实现前：单测 3 断言 + IT-2 4 断言失败且失败点全部落于新断言（切出灭 `(0,0,0)` / 启动零下发 / 交错序列含灭灯）。
