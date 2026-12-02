# quickstart.md — asset-build 公共·可运行端到端验证

> 20261028_specs-rewrite 结构迁移：按新规范（specify/ 单目录）重写落盘，需求口径与编号不变（受影响 AC：全部）。（原 `./quickstart.md` 平移；历史看 git。）

> 各 AC/TP 的执行命令与环境纪律的**单一归宿**（./integration-test.md 只留指针，不复制命令）。所有命令在工程根（`/home/leiyf/esp/xiaozhi-esp32-event-xiaozhi`）执行；IDF 环境先 `. '/home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh'`（仅激活 IDF，无需 conda）。
>
> **迁移轮纪律**：本迁移为文档结构对齐，**不重跑构建/测试**（并行 agent 共用构建目录，执行会互毁）。以下命令为落地/后续验证的既有判据归宿；运行级/逐板项标为条件项，据实记 SKIPPED，不伪造。

## 1. 构建主闸（AC-3/AC-4 / TP-2）

```bash
cd xiaozhi-esp32-embedded2 && idf.py build          # 期望退出码 0，产出 build/assets.bin（== 当前板资源分区声明）
```

- 判定：`build/assets.bin` 存在且字节大小 == 当前板 `partitions.csv` 的 `assets` size；`build/flash_args` 含 `assets` 分区行。
- **现状事实（read，非本轮重跑）**：默认板（BOARD=qemu）已存在 `build/assets.bin` = 10354688 B（0x9E0000 == QEMU assets 声明），证明几何推导 + 构建产物在位。

## 2. 结构断言组（静态扫描类 AC 判据；符号真源见 xiaozhi-esp32-embedded2-api.md / data-model.md）

```bash
cd xiaozhi-esp32-embedded2
# AC-1/AC-4（TP-1 接线复用 + 无手动脚本 + 引用单源目录）：
grep -nE 'partition_table_get_partition_info\(assets_size .*--partition-name assets.* "size"\)' CMakeLists.txt
grep -nE 'esptool_py_flash_to_partition\(flash assets' CMakeLists.txt
grep -nE 'add_dependencies\(flash assets_img\)' CMakeLists.txt
grep -nE '\-\-src .*main/assets' CMakeLists.txt        # 生成器引用统一资源源目录
# AC-3（几何从分区表推导、禁写死）：
grep -nE 'block_count|BLOCK_COUNT' tools/mkstorageimg/mkstorageimg.c   # 块数由 size/BLOCK_SIZE 推导；无写死 2048
# AC-2/AC-5（类型零知识递归拷贝 + 相对路径映射）：
grep -nE 'walk|ensure_dir|copy_file|lfs_mkdir|lfs_file_write' tools/mkstorageimg/mkstorageimg.c
# AC-6（空目录兼容：源不存在→空镜像不报错）：
grep -nE '不存在或非目录.*空镜像|仅格式化|S_ISDIR' tools/mkstorageimg/mkstorageimg.c
# AC-7（健壮失败 + 清理）：
grep -nE 'size % BLOCK_SIZE|不是 block_size.*整数倍|unlink\(out\)|return 1|return 2' tools/mkstorageimg/mkstorageimg.c
# 框架挂载标签/基路径对端（引用 framework，非本组件定义）：
grep -nE 'kStoragePartitionLabel.*"assets"|kStorageBasePath.*"/assets"' components/framework/storage/storage.cc
```

- 判定口径：断言以 grep 命中计数与「须为空/须命中」为准；控制流类（失败退出码、unlink 清理、相对路径映射、空源退化）以代码审查双锚，不接受人工目视关键词。
- **偏差登记**：生成器落点 `tools/mkstorageimg/` 在 `db1f1d4 小猫数字人` 曾迁入 `main/assets/mkstorageimg/`（与旧 design C1/C5 不一致），已于 `2026-11-05` 清理轮迁回 `tools/`（并改由 CMake 在 build 目录编译、不再有 `build.sh` 与预编译二进制）。AC-1「无中央打包脚本」判据以 `tools/mkstorageimg/` 为准（见 embedded2-api 偏差②/④）。

## 3. 多消费方实资源校验（AC-8 / TP-5，host 挂载列目录）

```bash
# host 挂载既有 build/assets.bin（同几何 littlefs）列目录，核对各消费方子路径文件在位：
ls -l xiaozhi-esp32-embedded2/build/assets.bin                 # 大小==当前板 assets 分区声明
# 用 littlefs 宿主工具列目录（或运行期读回，见 §5）：核对
#   /assets/clock/clock.bin、/assets/font/*.ttf、/assets/xiaozhi/0/emote.bin、/assets/xiaozhi/1/
# TP-7 闭环核验（应不再出现）：列目录不应出现 /assets/mkstorageimg/*（工具已移出资源源目录）
```

- 判定：三类消费方子路径文件按相对路径正确落入即 AC-5/AC-8 达成；若出现 `mkstorageimg/` 子目录内容 → 印证工具自包含缺陷回归，须排查 `tools/` 是否被误放回 `main/assets/`。

## 4. 健壮性负向用例（AC-6/AC-7 / TP-6）

```bash
# (a) 空/缺源目录兼容：临时移走 main/assets 内容后 idf.py build → 应产出合法空镜像、不报错
# (b) 超容失败：把超过当前板 assets 分区容量的内容放入源目录 → 生成器非零退出使构建失败
#     期望：mkstorageimg 打印 'lfs_file_write ... failed (容量不足?)' 且 unlink(out) 无残留半成品
# (c) 几何异常：--size 传非 4096 整数倍 → 返回码 2 '不是 block_size 整数倍'
```

- 现状事实：上述 (a)(b)(c) 在 2026-09-20 旧 verify 轮（tasks T13/T15）已以 host 直跑生成器方式验证（超容 2MB 塞 1MB 分区 → exit 1 且无残留；源不存在 → 空镜像），AC-7 负向 PASS。本迁移轮不重跑。

## 5. 设备运行级验证（条件项：AC-5/AC-6/AC-8 运行项 / TP-3 / TP-4 逐板）

**前置（环境前提，非本轮执行）**：
- 逐板 `idf.py build` 需切板且注意 **sdkconfig 已按板隔离**（非 qemu 板用 `sdkconfig_<BOARD>`，见根 CMakeLists 选板逻辑）——旧 tasks T14「QEMU 1MB 构建待补（需 rm sdkconfig 清缓存）」在此机制下已消解缓存冲突，属条件项待重跑确认。
- 设备侧 `fopen` 读回需空闲 QEMU 实例或真机（AGENTS 端口纪律：AI 自启只用 5590–5599 段，避开用户占用的 5555/5557）；观察冷启动挂载 `/assets` **不报** `Corrupted dir pair`，并可读回源顶层与子目录文件。

**期望日志序列**（TP-3）：
```
Storage::Init() 挂载 /assets 成功（无 'Corrupted dir pair' / 'partition "assets" could not be found'）
消费方日志：digital-human 活动槽加载 / clock-theme '时钟皮肤就绪：/assets/clock/clock.bin' / font 加载
```

- **本轮判定**：设备运行级 TP-3 / 逐板构建 TP-4 属环境依赖条件项，迁移轮不执行 → 记 `SKIPPED(env)` 于 `.loop-state.json`，不判 FAIL、不伪造 PASS。host 挂载列目录（§3）为同几何等价校验，作为现状判定依据。

## 6. 已知环境偏差

- 生成器落点已于 `2026-11-05` 清理轮回溯至 `tools/`（移出 `main/assets/`），旧 `main/assets/mkstorageimg/` 落点为历史；编译改由根 CMake 在 build 目录产出 host 工具，不再有 `build.sh` 与预编译二进制。
- 工具子目录自包含缺陷（`main/assets/mkstorageimg/` 被递归拷进分区）已随落点迁回 `tools/` 闭环（见 spec F-2 偏差④ / TP-7）。
- 各板 assets 分区容量互异且随组件演进变化（QEMU 扩容、moe 新增），几何判据始终以"大小==分区声明"表述，不锁死具体字节。

## 变更记录

- 20261020_asset-build 迁移新建：命令自旧 `design.md` §测试计划 TP-1~TP-4 与 `spec.md` §验证手段口径迁入，按现码路径修正生成器落点（偏差②）、新增 TP-5/TP-6/TP-7 断言；逐板/设备运行级标条件项不重跑。

## 工程约束（自 spec.md「工程约束（构建/验证纪律）」迁入，20261028_specs-rewrite）

- **介质与时机边界（非目标）**：不引入运行期写资源分区的路径（OTA / USB / 串口写分区均不在本组件）；运行期对该分区只读（由 framework storage 文件后端提供，其接口契约归 framework，本组件仅引用）。
- **与 multilingual 的关系（维持既有裁定，不改动）**：multilingual 默认资源走固件内嵌（编译期进固件应用分区，与本 littlefs 数据分区介质/时机均不同），其 `/assets/locales` 仅作运行期可选覆盖层；本流水线只烤单源资源目录进分区，二者无共同源、无双源漂移。multilingual 组件旧目录尚存（批次 C，`specs/multilingual/`，**迁移进行中**），其 locales 打包引用为旧路径口径，本组件不改其内容。
- **分区容量规划**：各板资源分区大小/Flash 容量规划沿用各板 `partitions.csv`，本组件不定义分区大小（数字人扩容触发的 QEMU 分区配比调整见 digital-human 组件，非本组件）。
- **范围边界（非目标）**：资源内容业务语义（emoji 长相、模型精度、主题包结构、字体子集）、各消费方运行时装配/热替换/回滚，均归各资产源/消费组件。
  - 变更记录：
    - 20261020_asset-build 新增（原范围章节 + 与 multilingual 一致性裁定，2026-09-20；multilingual 引用注「迁移进行中」）。
