# main/assets/ —— 统一资源目录（asset-build）

构建期，本目录下的**全部内容**会被烤进 `assets` littlefs 分区（挂载点 `/assets`），
随 `idf.py build` 自动生成镜像、随 `idf.py flash` / QEMU 启动直接固化，**不分两步、不在运行期填充**。

## 规则

- 把需要内嵌进固件的资源（字体、emoji、表情包、模型、提示音、配置文件等）放在本目录下。
- **扁平保留相对路径**：`main/assets/foo.png` → 设备端 `/assets/foo.png`；
  `main/assets/sub/x.bin` → 设备端 `/assets/sub/x.bin`。
- 对资源类型零知识：构建脚本不区分字体/模型/emoji，只是通用拷贝。
- 本目录为空（或不存在）时，仍会产出**合法的空 littlefs 镜像**，构建不报错。
- 资源总大小不得超过本板 `partitions.csv` 中 `assets` 分区容量，否则 `idf.py build` 会显式失败。
- 运行时只读访问 `/assets`（由 `framework::storage::Storage::file()` 提供）。

## 约定

- 请勿在此放会被代码直接 `#include` 的编译期头文件（那类用 `EMBED_FILES` 或源码）。
- 大体积模型（如 esp-sr）可按 `sdkconfig` 选项挑选后放入本目录对应的子目录。

## 目录布局（现状）

| 路径 | 内容 | 读取方 |
| --- | --- | --- |
| `xiaozhi/0/emote.bin` | 数字人主题包（A/B 双槽的活动槽出厂预置）。**实测 1,218,112B ≈ 1.16MiB（XZRG v3：RGB565+A8 紧凑 + 逐素材 zlib level 9，较 v2 未压缩的 5,307,464B ≈ 5.06MiB 降 77%，见 AC-74/T23-7）**；旧记录的 ≈2.24MB / ≈5.06MiB 均已过期，勿再引用 | `main/digital_human`（启动按 NVS `xiaozhi_slot` 加载，设备端按 entry 独立 inflate 展开回 RGBA8888 合成） |
| `xiaozhi/1/` | 数字人主题包**备份槽**（出厂为空；运行期 `human update <url>` 下载落此并翻槽） | 同上，见 `design §15` |
| `clock/clock.bin` | 时钟主题容器（七张星期底图 + 布局 + 动态层，由 `xiaozhi-esp32-scripts/make_clock_assets/build_clock_theme.py` 生成） | `main/clock/clock_theme.cc` |
| `sleep/0/`、`sleep/1/` | 睡眠主题包**双槽占位**（**出厂零主题资源**：两槽各仅含 `KEEP.md` 防格式化丢弃）。主题资源**唯一权威副本在服务端** `xiaozhi-esp32-server/data/sleep/<id>/`（底图 jpg 360×360 baseline·4:4:4 + 动画 fxz（SFXZ）+ 可选 `scene.json` 场景定义），由服务端打包为**单文件容器** `sleep_<id>.sltp`（`SLTP` v1）下发，设备整包校验后解包写入备用槽并翻 NVS 活动槽 `sleep_theme_slot` 生效 | `main/sleep/sleep_theme_download.cc`（下载/校验/解包/翻槽）、`main/sleep/sleep_dial.cc`（`DecodeScene` / `LoadResources`，路径 `/assets/sleep/<slot>/sleep_<scene>.*`）；格式判据见 `specs/specs/sleep/specify/data-model.md` §5 |
| `wake_word/` | **统一 SR 模型根目录树**（esp-sr `MODEL_IN_SDCARD` 目录模式扫描根，20261122_vadnet-bargein 由「唤醒词根」扩名）：出厂预置默认词 `wn9l_nihaoxiaozhi_tts3/`（「你好小智」，specs/specs/wake REQ-23/AC-30，**永不覆盖、恒作回退**）与 **vadnet 神经 VAD 模型** `vadnet1_medium/`（≈287KiB，供 AFE 播放期 barge-in 抗噪判定，缺失时 AFE 回退 WebRTC VAD）；另预置**双下载槽** `wn9_slot0/`、`wn9_slot1/`（README 占位，esp-sr 只认带 `_MODEL_INFO_` 的子目录故纯占位安全跳过）。唤醒词模型由应用侧 `WakeModelUpdate` 经服务端下载（manifest + sha256 校验）**双槽翻槽**写入（2026-11-22，对齐数字人 `xiaozhi/0|1` 模式：覆盖下载进备槽、活动槽不动、完整落盘后按备槽名热装载并降级旧槽——不按词建目录，运行期禁 mkdir（littlefs assert，见 `theme_updater.cc` 同款纪律）且 esp-sr 物化按目录数吃内存；活动指针 = 槽内 `_MODEL_INFO_` 是否在位，flash 自描述免 NVS；`_MODEL_INFO_` 最后写保证中断不混搭），`EspWakeWord::SetModel(<槽名>)`（deinit→重扫）热装载；vadnet 内容缓冲走长寿命静态缓存（跨热切换地址不变，见 `wake_net.cc`） | 板级 `WakeDevice`（`EspWakeWord`，扫描 + 前缀过滤物化：`wn` 前缀归唤醒、`vadnet` 前缀归 AFE VAD） |
| `font/*.ttf` | latin / CJK 常用字 / subset 字体 | `framework::display_font` |
| `human/human.bin` | 预留（当前无代码引用） | — |

> 数字人主题包**不再随固件 app 镜像嵌入**（不占 OTA 分区空间），本目录是其唯一出厂来源；
> 双槽 + NVS 活动槽 + 下载-校验-翻槽的更新机制见 `specs/specs/digital-human/spec/spec.md`（F-12~F-15）。
