# 20261128_tts-language-route 交付证据快照

## 任务 → AC → 证据

| 任务 | AC / 集成点 | 证据 |
| --- | --- | --- |
| T75 单测先红 | AC-176~181 | 先写 `tests/test_tts_language_route.py`，初始 `ModuleNotFoundError`（红）；实现后 6/7 passed |
| T76 配置模板 + 运行配置 | AC-176、AC-180 | `config.yaml` 新增 `tts_language_route`（默认关闭）+ `TTS/KokoroEnTTS`（本地 sherpa_onnx/kokoro）；`data/.config.yaml` 启用路由；yaml.safe_load 通过 |
| T77 语言路由纯函数 + 装配点 | AC-176、AC-177、AC-179、AC-181 | `core/utils/tts_language_route.py` + `core/connection.py::_tts_config_for_role` 先选 provider 后角色叠加；T75 单测转绿 |
| T78 AC-180 本地实跑 | AC-180 | `models/kokoro-multi-lang-v1_0/` 实跑英文文本产出 172,740 B wav（load 2.6s / synth 4.61s / sid=0），零凭证、无 `SKIPPED(env)`；sid 0/1/2 冒烟 RTF 1.49/1.19/1.03 |
| T79 IT-26 集成测试 | IP-26 / IT-26、AC-178 | `tests/it/test_tts_language_route_it.py` 七组断言 7 passed；已回填 `integration-test.md` |
| T80 全量回归 | AC-181 | 定向 14 passed；`test_role_voice_it.py` 回归项修复后 20 passed；全量 940 passed，剩余失败均基线既有（模板断言 PiperStream/EOU 与 master 现状不符、真机 IT 环境项、`test_clock_package_import.py` 模块缺失） |

## 回归修复记录

- 发现：`_tts_config_for_role` 无条件 deepcopy 破坏 AC-114「无角色返回原 config 对象」`is` 语义（`test_role_voice_it.py` 4 例失败）。
- 修复：选中配置名未变时返回 `self.config` 原对象，仅语言路由真正改配置名时深拷贝 + 改写 `selected_module.TTS`；修复后 role_voice 全绿。

## 零回归基线判定

- `git show master:config.yaml` 确认 master 本就无 `PiperStream`/`KokoroTTS`、`selected_module.TTS != PiperStream`、EOU 默认启用 → 相应模板断言失败为基线既有，非本需求引入。
- 本需求 diff 未触碰上述键（仅新增 `tts_language_route` 与 `KokoroEnTTS`）。
