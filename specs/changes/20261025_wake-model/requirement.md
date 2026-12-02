# 需求规格：moe 板本地语音唤醒模型出厂预置（assets 出厂来源 + 分区扩容）

## 0. 需求元信息

- 变更来源：2026-10-25 用户侧运行日志——
  `W EspWakeWord: wake model not found: /assets/wake_word (set model path / flash assets)`
  `W MoeWake: 本地语音唤醒模型不可用，唤醒检测降级（IsAvailable=false）`
- 类型：同源增量（wake F-1 检测能力域补全 + board-moe F-3 分区布局调整；能力落地，非纯缺陷恢复）
- 关联需求：`20261020_wake`（组件合并总工单，REQ-1~22 / AC-1~27）；`20261020_board-moe`（组件合并总工单，REQ-1~12 / AC-1~20）；`20261020_asset-build`（assets 出厂烤入管线，本需求只消费不改其机制）
- 影响的聚合根 specs 清单：
  - `specs/specs/wake/`（修改：F-1 追加 REQ-23 / AC-28；plan 符号补录）
  - `specs/specs/board-moe/`（修改：F-3 追加 REQ-13 / AC-21（分区扩容）；plan data-model 分区表同步）
- 状态：进行中（完工后由 converge 更新 `changes.md` 状态）

## 1. 原始需求

> 用户侧诉求（2026-10-25，由日志转述）：moe 真机本地唤醒不可用，日志提示唤醒模型缺失，要求本地语音唤醒可用。

根因定位（实现侧事实，非需求假设）：

- `board_moe` 已落真检测链路（`MoeWake` 设备 + `EspWakeWord` 检测器），但唤醒模型权重从未进入 assets 分区：`main/assets/` 下无 `wake_word` 资源。
- 运行时加载路径（`wake_net.cc`）：先 `esp_srmodel_init("/assets/wake_word")`（ESP 平台上按**分区标签** mmap，`/assets/wake_word` 非合法分区名必失败）→ 回退把 `/assets/wake_word` 当**打包 srmodel 二进制** `fopen` 整读后 `srmodel_load()`（已核实其按 esp-sr `pack_model.py` 打包格式解析）→ 文件不存在 ⇒ 告警降级。
- 模型权重就在仓内：esp-sr 托管组件自带 `wn9l_nihaoxiaozhi_tts3`（与 `sdkconfig_moe` 启用的 `CONFIG_SR_WN_WN9L_NIHAOXIAOZHI_TTS3` 对应），可用 esp-sr 官方打包脚本按 sdkconfig 生成 `srmodels.bin`（实测 ≈285.6 KiB）。
- **容量缺口**：`main/assets/` 现有资源 7,750,627 B，moe 板 assets 分区 0x7A0000=8,028,160 B，剩余 277,533 B < 打包后模型 ~292,609 B（+littlefs 元数据）——放不下，须扩分区。
- moe 板 Flash 16MB 已满布（ota_0/ota_1 各 0x420000=4.125MiB，app bin 实测 ≈3.58MiB，槽余量 ~0.54MiB）——扩 assets 只能压缩 OTA 槽。

## 2. 需求条目（REQ-*）

### REQ-23（wake 组件）本地唤醒模型资源出厂预置

具备本地唤醒检测能力的板型（moe），其唤醒模型权重须随 assets 分区**出厂预置**：构建期自动把按 sdkconfig 启用模型打包出的 srmodel 二进制放进 `main/assets/wake_word`（沿用 asset-build「本目录全部内容烤入 assets」既有管线，不新增烧录步骤），运行时 `MoeWake` 检测器可加载成功、`IsAvailable()` 返回真，日志不再出现 `wake model not found`。

- REQ-23.1：模型资源以**打包 srmodel 二进制**（单文件 `/assets/wake_word`）为出厂形态，与既有回退加载路径（`srmodel_load`）匹配；不新增加载代码、不改 `kModelPath` 常量。
- REQ-23.2：打包内容按**当前 sdkconfig 启用的模型**生成（本批 = `wn9l_nihaoxiaozhi_tts3`）；换唤醒词/换模型时只换资源文件，不改加载链路。
- REQ-23.3：assets 分区容量不足时须**显式失败**（沿用 asset-build「超限构建报错」既有纪律），不允许静默截断或运行期半可用。
- REQ-23.4：无本地唤醒能力的板（qemu）不因该资源新增任何唤醒行为（其板级配置未启用 WakeNet，资源仅占用分区空间）；共享 `main/assets/` 的其它板（1.75C）分区余量充足、不受影响。
- REQ-23.5：`main/assets/README.md` 目录布局表须同步登记 `wake_word` 资源行（自洽纪律）。

### REQ-13（board-moe 组件，实现轮编号定为 REQ-17）assets 分区扩容：压缩 OTA 双槽

moe 板分区表调整：OTA 双槽 `0x420000`（4.125MiB）→ `0x3F0000`（3.875MiB，各缩 192KiB），assets 分区起始前移至 `0x800000`、大小扩至 `0x800000`（8MiB，与 board_qemu 同几何），Flash 末端仍对齐 16MB（`0x1000000`）。
（实现修订记录：初稿按「OTA 各缩 32KiB、assets @0x850000/0x7B0000」设计，构建实测三轮修正——① app 分区须 64KiB 对齐，ota_0 结束 0x438000 非对齐令 ota_1 顺接对齐至 0x440000（结束 0x858000）与 assets 起点重叠；② 0x7B0000 装不下「现有资源+模型+littlefs 元数据」（No more free space）；③ 0x7B8000 仍不足（littlefs 以 4KiB block 分配，数据+元数据块数超限）。终版 OTA 双槽取 0x3F0000——ota_0 结束 0x410000 恰 64KiB 对齐（无空洞）、ota_1 结束 0x800000，assets 独享整 8MiB；当前 app 实测 ≈2.31MiB（数字人资源已外置 assets），单槽余量 ≈1.57MiB，即便回到历史峰值 3.58MiB 仍余 ≈0.3MiB。）

- REQ-13.1：OTA 双槽保持**等大**（OTA 更新写对侧槽，双槽不等大时以小者封顶）；压缩后单槽余量在当前 app 实测（≈2.31MiB）下 ≥1.5MiB，且按历史峰值 app（≈3.58MiB）仍 ≥0.29MiB；OTA 双槽布局（REQ-4/REQ-38 口径）与既有板对齐纪律不变。
- REQ-13.2：assets 新容量须 ≥ 现有资源 + 唤醒模型 + littlefs 元数据（构建期 `mkstorageimg` 实际生成成功为判据）。
- REQ-13.3：分区表注释须更新（OTA 槽取值理由、assets 容量依据），保持「分区表自解释」既有惯例。

## 3. 业务影响面

| SPEC ID | 受影响对象 | 类型 | 风险 | 说明 |
| --- | --- | --- | --- | --- |
| wake | F-1 检测能力 | 能力落地（REQ-1 二期真检测的 moe 板资源侧前置） | 中 | 模型可用后 moe 板 `IsAvailable()=true`，本地唤醒链路首次具备真检测前提；`wake model not found` 告警消除 |
| board-moe | F-3 分区布局 | 构建配置变更 | 中 | OTA 槽缩 32KiB（余量仍 ~0.5MiB）；分区表变更后**已烧录设备需重新烧录全量镜像**（旧 app 的分区表认知失效风险：otadata 指向旧布局的槽偏移——实际双槽起始未变，风险低，但升级流程必须整包重烧） |
| asset-build / qemu / 1.75C | assets 管线 | 无机制变更 | 低 | 仅多一个资源文件；qemu assets 8MB / 1.75C ~9.9MB 余量充足 |

## 4. 未知项与假设

- U-1 假设：打包只含 `wn9l_nihaoxiaozhi_tts3` 一个模型（sdkconfig_moe 仅启用该 WakeNet + WebRTC 版 NS/VAD——后两者为纯算法库、无模型文件）。验证方式：打包脚本输出报告 + `srmodels.bin` 体积核对。
- U-2 假设：真机唤醒实测依赖麦克风与现场人声，**本轮不执行**（用户侧条件项）；本轮验收以「构建成功 + assets 镜像含模型 + 启动日志不再出现 `wake model not found`（用户侧复核）」为界，不伪造运行级 PASS。
- U-3 原文未定义：模型资源是否跨板共享（qemu/1.75C 也烤入）；假设：共享（`main/assets/` 为统一出厂来源的既有约定），293KiB 对两板余量无压力。验证方式：两板构建（1.75C 列回归）。
