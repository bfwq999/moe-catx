# 20261118_wakenet-switch 交付证据快照（③ IMPLEMENT 阶段 C，2026-11-19）

> 交付闸门通过、自动合并主干前留证；本文件随需求台账永久保留（过程数据不留痕的例外：任务→AC→证据映射）。

## 1. 需求与批次

- 需求 ID：20261118_wakenet-switch（分支 `xiaozhi-esp32-wake`，worktree `/home/leiyf/esp/xiaozhi-esp32-wake`）
- 批次：`20261118_wakenet-switch-01`（frozen 2026-11-19）；CHK/DEC 经用户批量拍板按推荐（留痕 requirement.md §4），7a/7c 显式豁免
- 受影响聚合根：wake（主）+ xiaozhi-service + moecat-device + qemu（联动废止）

## 2. 任务 → AC → 证据

### wake（T-21~T-26 → AC-30~33）

| AC | 判据 | 证据 | 状态 |
| --- | --- | --- | --- |
| AC-30 默认词出厂装载 | UT 装载锚点 | qemu UT `AC_30_default_model_ready` PASS（串口「Wake word(wn9l_nihaoxiaozhi_tts3), freq: 16000」+「本地语音唤醒已就绪」）；`run_wake_ut.sh` 退出 0 | PASS |
| AC-31 本地在位切换 | 热装载全链 | qemu UT `AC_31_reload_default_model` PASS——**真实 esp-sr deinit→重扫→create 全链实证**（`PadSdcardListForDeinit` 影子补齐规避 esp-sr 2.4.7 sdcard 列表 deinit 非对称缺陷）；检测语义零回归 | PASS |
| AC-32 下载装载链与降级 | host UT + qemu 降级 | host `test/wake_model_gate` 5/5 PASS（名称门控四分支/manifest 严检/文件数边界/SHA-256 NIST 向量）；qemu UT `AC_32_missing_model_falls_back_to_default`（ESP_ERR_NOT_FOUND + 回退默认词保持可用）+ `AC_32_invalid_name_rejected` PASS | PASS |
| AC-33 MultiNet 零残留 | 静态 grep + 三板构建 | 全仓 `EspMultiNet/SetWakeCommand/multinet_/bot_name/bot_name_pinyin/mn6_cn` 零命中（代码面；注释性历史标注除外）；三板 `idf.py build` EXIT=0 | PASS |

### xiaozhi-service（T-46~T-52 → AC-131~138）

| AC | 证据 | 状态 |
| --- | --- | --- |
| AC-131 固化清单+查询接口 | `tests/test_wake_model_api.py`（清单 9 项/默认标记/磁盘对账） | PASS |
| AC-132 枚举校验与回显 | `tests/test_device_wake_word.py`（携带/force 三态/update 三态/清单外与类型拒绝/trim） | PASS |
| AC-133 模型文件分发 | `tests/test_wake_model_api.py`（manifest sha256 磁盘对账/字节级下载/穿越与清单外 404） | PASS |
| AC-134 OTA 恒携带三键 | `tests/test_wake_word_ota.py`（设置/未设=默认/未绑/bot_name 键消失/既有键零回归） | PASS |
| AC-135 WS 热更新帧 | `tests/test_device_wake_word.py`（帧形态/清空 resolve 默认词/update 推送/失败零推送） | PASS |
| AC-136 提示词注入 | `tests/test_role_prompt_file.py::TestWakeWordSentence_AC136`（前置角色段/单独成段/默认零回归/description 共存） | PASS |
| AC-137 存储迁移 | `tests/test_wake_word_migration.py`（旧 schema→实跑迁移→wake_word 在位/bot_name 删除/存量保留） | PASS |
| AC-138 bot_name 残留清零 | 全仓 grep 零命中（代码面）；bot_name_pinyin.py 删除、pypinyin 移出 requirements | PASS |

### moecat-device（T-22~T-26 → AC-29~31 + AC-2/26/27 换代）

| AC | 证据 | 状态 |
| --- | --- | --- |
| AC-29 注册屏选词 | `DeviceRegister.test.tsx`（渲染树两输入框+选择行/默认预选/弹层往返/bind 恒携带默认模型名/重绑同携） | PASS |
| AC-30 编辑页选词 | `DeviceEdit.test.tsx` + `DeviceEditIT.test.tsx` 真装配（回显嗨乐鑫/弹层改选小爱同学保存携 wake_word/选回默认词回默认/详情卡回显） | PASS |
| AC-31 详情展示 | `DeviceDetailScreen` wakeWordText 回退默认词文本（IT 详情卡断言） | PASS |
| AC-2/26/27 换代口径 | 上述套件断言更新（device 域 jest 80/80 绿） | PASS |

### qemu（T12~T13 → AC-24）

| AC | 证据 | 状态 |
| --- | --- | --- |
| AC-24 零残留+单检测器+热装载降级 | 静态 grep 零命中 + `AC_32_missing_model_falls_back_to_default`（ESP_ERR_NOT_FOUND 保持默认装载不崩）+ 三板构建 | PASS |

## 3. 测试执行记录（本次执行、机器判据）

- server pytest：定向 4+1 文件 38 例全绿；全量 `pytest tests -q --ignore=tests/test_clock_package_import.py` 与 master 基线失败集同集零新增（`test_clock_package_import` 收集错误为 master 既有环境缺口，两端一致）
- mobile jest：device 域 80/80 + DeviceEditIT 8/8 绿；全量 5 失败与 master 既有同集（header-shell/OfflineForm/MoeCatSleepScreenIT）零新增；tsc 20 条与 master 同集零新增；我方文件 eslint 0 error
- embedded2：三板 `idf.py build` EXIT=0（qemu/moe/waveshare_amoled_175c）；host UT `wake_model_gate` 5/5；L1-QEMU `run_wake_ut.sh` 退出 0（`== 本地唤醒 UT PASS ==`）
- L2 启动链路 `run_boot_test.sh`：本分支 3 项失败（主轴迁移/主题加载/数字人就绪）——**master 基线复跑同集失败（2026-11-19 对账）**，属 qemu-wake 交付轮已留证的既有偏差（boot 卡死与 wake 无关：新旧固件 boot 卡点一致、失败集一致），零新增回归；升级条件归 qemu 底座/真机验收轮

## 4. 集成点矩阵

- wake IP-7/IT-7：host+qemu 档已落（真机在线热更端到端留 ⑤ 条件项，登记本期不做）；缺口 0
- xiaozhi-service IP-18/IT-18：server pytest + host/qemu UT 全落；缺口 0
- moecat-device IP-8/IT-8：DeviceEditIT 改写实落；缺口 0
- qemu IP-5/IT-5/IT-6：UT 换代实落；缺口 0

## 5. 既有偏差与遗留风险

1. **qemu L2 启动卡死（master 既有）**：主轴迁移/主题加载/数字人就绪三项在 master 与本分支同失败——20261117_qemu-wake 已留证（gen 几何校验越界致 L2 SKIPPED(env)）；本轮 GEN_EXIT=0、卡点前移至 app_main 早期，与 wake 改动无关（新旧固件卡点一致）。升级条件：qemu 底座工程排查 / 真机验收。
2. **真机在线热更端到端**：bind 选词 → OTA/WS 下发 → 下载装载 → 喊新词命中——需真机 + 在线服务端，归 ⑤ 用户验收（AI 侧已以 qemu UT 真实 esp-sr 装载链 + server pytest 全真路由承载机制面）。
3. **esp-sr detect 仿真边界（qemu F-CHA-06 承继）**：qemu 板 detect 计算步仍关断，运行级命中归真机（升级条件不变）。
4. **esp-sr deinit 影子补齐**：`PadSdcardListForDeinit` 属对 esp-sr 2.4.7 内部行为的规避（技术事实发现，非规范漏洞，I-4.6 不登记）；esp-sr 升级时需复核该 workaround。
5. **mbedtls→零依赖 SHA-256 选型偏差**：IDF v6 vendored mbedtls 4.x 无 legacy sha256.h（技术事实发现，I-4.6 不登记）；复杂度表与 api §6 已登记。

## 6. 提交清单（分支 xiaozhi-esp32-wake）

- c0897e2a feat(server) T-46~T-51
- edcafef3 feat(mobile) T-22~T-26
- 0e95f151 feat(firmware) T-21~T-26
- 12455914 chore(specs) 四组件 SPEC 增量与冻结
- （本提交）chore(specs) 阶段 C 回填与归档
