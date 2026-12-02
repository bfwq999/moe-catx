# 任务清单：framework 统一任务栈分配机制（在途）

## 20261101_task-launcher
本需求目标：在 framework 新增 task 子层（统一创建门面 `TaskLauncher` + 栈总账分层自持 + 放置回退 + 常驻水位监控 + 第三方外部登记），并把 framework 内部 3 个创建点及本工程 26 个创建点经门面迁移（原值平移，行为不变）。机制本体见 `specify/spec.md` F-9（AC-74~79）、`design.md` §5、api §8、data-model §10、integration-test IP-6/IP-7。

本需求独立验证（环境限制：本开发机无 ESP-IDF 工具链 idf.py/交叉编译器，故 `idf.py build`、host ctest、QEMU 运行级验证均需在用户环境执行；T1–T6 代码已落地但未在此编译/运行核验）：① framework 构建通过且 `check_task_caps.sh` 收口扫描零命中（白名单=门面实现+第三方）；② host ctest 放置决策四路径全绿（AC-76）；③ QEMU 启动监控周期日志任务集合 ⊇ design §5.2 基线「经门面」任务名、阈值注入触发 ≥1 条告警（AC-74/75/77/79）；④ 聚合脚本报表与 design §5.2 基线一致（AC-75/79）。

- [x] T{i} [P] 地基：framework 构建登记——`CMakeLists.txt` 的 `FRAMEWORK_INCLUDE_DIRS` 追加 `task/include`（14→15 项），门面声明可被各模块包含
  - 输入: 现有 `FRAMEWORK_INCLUDE_DIRS` 列表；输出: 追加 `task/include`；不变量: 仅增项不改既有路径；验收点: ↔ AC-74（构建登记）；文件范围: 允许 `framework/CMakeLists.txt`；验证命令: `idf.py build`（或 `cmake -S . -B build` 配置阶段不报错）
  - 依赖: 无

- [x] T{i} [P] 地基：新增 `task/include/task_spec.h`——`TaskDomain{kInternalFirst,kPsram}`、`TaskCriticality{kStartupCritical,kOptional}` 枚举；`TaskSpec{name,stack_bytes,priority,core,domain,critical}` 六要素结构体；`kExternalTasks`（第三方 78__esp-ml307 六任务 name/stack_bytes 外部登记表，供聚合脚本读取，不产生创建）
  - 输入: data-model §10 枚举与字段约束（原文：stack_bytes size_t、core -1 不绑核）；输出: 头文件声明，零实现符号；不变量: 枚举取值与 data-model §10 严格一致；验收点: ↔ AC-75；文件范围: 允许 `framework/task/include/task_spec.h`；验证命令: `idf.py build`（头文件可编译）
  - 依赖: 无

- [x] T{i} 地基：新增 `task/task_launcher.cc` + `task/include/task_launcher.h`——`Launch(const TaskSpec&, TaskFunc, void* arg)->bool`：kInternalFirst 先 `xTaskCreateWithCaps(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)` 失败自动重试 `MALLOC_CAP_SPIRAM`；kPsram 仅 PSRAM 不回退；双域失败输出 ERROR 日志（含任务名+片内/PSRAM 余量）返回 false（仅上报、不中止、criticality 由调用方消费）；创建成功注册句柄入运行时注册表（供监控遍历）
  - 输入: TaskSpec 描述符 + 入口函数；输出: 任务句柄或失败；不变量: 直接系统创建接口调用仅限本文件 + 第三方（design §5.1 收口判据）；验收点: ↔ AC-74, AC-76；文件范围: 允许 `framework/task/`；验证命令: `idf.py build`
  - 依赖: T2

- [x] T{i} [P] 地基：新增 `task/task_mon.cc` + `task/include/task_mon.h`——监控任务自持自登记（优先级 1、栈 3072、不绑核），周期（CONFIG_XZ_TASK_MON_PERIOD_MS）采样已注册任务 `uxTaskGetStackHighWaterMark` 与 `heap_caps_get_free_size/largest_free_block`（INTERNAL/SPIRAM），低于 CONFIG_XZ_TASK_MON_*_MIN_BYTES 输出告警日志并节流（同任务告警间隔≥1 周期）；PSRAM 域不存在（QEMU）时该段自动失效不误报；其自身经 Launch 创建
  - 输入: 运行时注册表（T3 提供）；输出: 周期日志；不变量: 采样不加锁于被监控任务、不阻塞其行为；验收点: ↔ AC-77；文件范围: 允许 `framework/task/`；验证命令: `idf.py build`
  - 依赖: T2, T3

- [x] T{i} [P] 地基：framework 增加 Kconfig（projbuild）——`CONFIG_XZ_TASK_MON_ENABLE`（y）、`CONFIG_XZ_TASK_MON_PERIOD_MS`（30000）、`CONFIG_XZ_TASK_MON_INTERNAL_MIN_BYTES`（16384）、`CONFIG_XZ_TASK_MON_SPIRAM_MIN_BYTES`（65536），工程级默认、板级可覆写
  - 输入: data-model §10 键名与默认值（原文）；输出: Kconfig 项；不变量: 键名与 data-model §10 一致；验收点: ↔ AC-77；文件范围: 允许 `framework/Kconfig.projbuild` 或 `framework/Kconfig`；验证命令: `idf.py menuconfig` 可查到四项（或 build 不报错）
  - 依赖: 无

- [x] T{i} 功能：framework 内部 3 创建点经门面迁移（原值平移）——`esp_event_bus.cc` fw_evt 的 esp_event_loop_args_t.stack_size 取 TaskSpec 值 16384（行为不变）；`ws_service.cc` fw_ws_conn（16384/priority5/-，kInternalFirst 语义保留）改用 Launch；`mcp_server.cc` mcp_worker（8192/priority5/-，kInternalFirst）改用 Launch
  - 输入: design §5.2 基线表对应三行；输出: 三处改走 Launch，参数原值平移；不变量: 任务名/栈/优先级/绑核/放置域不变；验收点: ↔ AC-74, AC-79；文件范围: 允许 `framework/event/esp_event_bus.cc`、`framework/ws/ws_service.cc`、`framework/mcp/mcp_server.cc`；验证命令: `idf.py build` + `check_task_caps.sh` 收口零命中
  - 依赖: T3

- [x] T7 功能：扩展 `test/boot/check_task_caps.sh`——新增规则①门面外系统任务创建接口（`xTaskCreate*`）直接调用白名单（仅 `components/framework/task/` 与 `components/78__esp-ml307/**`）零命中；②聚合各模块 TaskSpec 表输出栈总账与预算合计报表（stdout），任务集合须与 design §5.2 基线一致
  - 输入: design §5.2 基线表、data-model §10 脚本规则；输出: 扩展脚本；不变量: 白名单与 design §5.1 收口判据一致；验收点: ↔ AC-74, AC-75；文件范围: 允许 `test/boot/check_task_caps.sh`；验证命令: `bash test/boot/check_task_caps.sh`
  - 依赖: T2

- [x] T8 测试：host ctest 放置决策纯函数（UT-77，测试名带 AC-76）——覆盖 ①片内充足→选片内 ②片内不足/PSRAM 充足→回退 PSRAM ③双域不足→失败原因码不选域 ④kPsram 片内充足不回退，四路径；先写失败、实现后转绿
  - 输入: design §5.1 放置决策口径；输出: `test/task/task_launcher_test.cc`（host ctest，纯逻辑抽离决策函数）；不变量: 断言按 AC-76 判定句；验收点: ↔ AC-76（IP-7）；文件范围: 允许 `test/task/`（遵循工程 host 测试约定，先查 `test/` 现有主机测试目录与 CMake 注册）；验证命令: host 侧 `ctest --test-dir build/host -R task_launcher`
  - 依赖: T3

- [ ] T9 测试  # 阻塞：需完整 `idf.py build` + QEMU 运行（本开发机无 ESP-IDF 构建环境），待用户在开发环境执行：QEMU 运行观测集成测试（UT-78 ↔ IP-6/IP-7，↔ AC-74/75/77/79）——断言①监控周期日志任务集合 ⊇ design §5.2 基线「经门面」任务名 ②QEMU（无 PSRAM）不输出 PSRAM 误报 ③板级 sdkconfig 调高片内阈值构建触发 ≥1 条告警 ④聚合脚本报表与基线一致；落 `test/task/` 运行级
  - 输入: integration-test.md IP-6/IP-7 四行断言；输出: `*IT` 测试类（类名取 IP 小节标题）+ 回填 integration-test.md；不变量: 测试装配走生产真实装配链（IP-6 同构声明）；验收点: ↔ AC-74, AC-75, AC-77, AC-79（IP-6/IP-7）；文件范围: 允许 `test/task/`（运行级 QEMU 测试约定目录）+ 回填 `integration-test.md`；验证命令: 端口纪律 5590–5599 的 QEMU 启动自测（停用 5555/5557）
  - 依赖: T4, T7

- [ ] T10 收尾：spec 状态回填——`spec.md` F-9 各 AC 由「未执行」更新为「已执行（本需求实现轮判定）」，并核对 design §5.2 基线与实际迁移点 diff 为空；converge 阶段清除本分节（历史见 git/change台账）
  - 输入: 实现轮全绿证据；输出: spec AC 状态更新；不变量: 不改动 F/AC 正文（仅状态位）；验收点: ↔ AC-74~79；文件范围: 允许 `specify/spec.md` F-9 状态位；验证命令: 人工核对
  - 依赖: T6, T7, T8, T9

可并行组：{T1, T2, T5}（地基准备，文件不重叠）；依赖顺序：T1, T2, T3, T4, T5 → T6, T7, T8, T9 → T10

## 20261109_device-http-auth
本需求目标：framework 新增 `auth/` 子层（设备凭证单点 `DeviceToken` + HTTP 装饰器 `AuthHttp` + 网络接口包装 `AuthNetworkInterface`），OTA 解析后 setToken 持久化 NVS（`dvc_auth`/`ws_token`），WS 同源读凭证；服务端鉴权中间件加设备 token 校验分支、`clock/today` 设备身份按绑定解析归属用户。机制本体见 `specify/spec.md` F-11（AC-91~97）、`design.md` §7、api C-1 §10、data-model §12、integration-test IP-10。

- [x] T1  地基：framework `auth/` 子层三件——`auth/include/device_token.h` + `device_token.cc`（进程内单点：`SetToken` 空串不覆盖、写穿透存储门面 namespace `dvc_auth`/键 `ws_token`、`GetToken` 内存缓存启动直载、`Clear` 仅测试/诊断）；`auth/include/auth_http.h` + `auth_http.cc`（装饰 `Http`：`Open` 前按让位规则注入 `Authorization: Bearer` + `Device-Id`/`Client-Id`（MAC 与 WS 同源），`SetAuthEnabled(false)` 按请求关闭，令牌经构造注入 getter，其余方法透传）；`auth/include/auth_network_interface.h`（包装 `NetworkInterface` header-only，仅 `CreateHttp` 返回装饰实例，其余透传）；framework `CMakeLists.txt` 源与 `INCLUDE_DIRS` 登记
  - 输入: api C-1 §10 契约 + data-model §12 键面；输出: auth 子层可编译登记；不变量: `78__esp-ml307` 零改动、`Http`/`NetworkInterface` 既有签名零改判、依赖方向不逆流；验收点: ↔ AC-91/92 载体、AC-94（白名单自身）；文件范围: `framework/auth/**` + `framework/CMakeLists.txt`；验证命令: `idf.py build` + host ctest（T5）
  - 依赖: 无

- [x] T2  接线：OTA setToken——`ota_service.cc` 响应解析成功路径在既有 `SleepThemeDownloader::SetUserToken` 旁调用 `DeviceToken` 单点 `SetToken(token)`（token 为空/缺失不调用，不覆盖既有值）；`user_token` 既有投递零改判
  - 输入: ParseOtaResponse 现有 `cfg->token` 提取；输出: 凭证持久化生产写入方唯一落点；不变量: OTA 失败/空 token 保留旧值（AC-91）；验收点: ↔ AC-91；文件范围: 允许 `main/ota/ota_service.cc`；验证命令: host 单测（T5）+ QEMU IT（T8）
  - 依赖: T1

- [x] T3  接线：应用装配包装 + WS 同源——`application.cc` 在取板级 `GetNetworkInterface()` 处包 `AuthNetworkInterface`（clock/dh/sleep/ota 消费链自动覆盖）；`ws/` 子层鉴权令牌改读 `DeviceToken::GetToken()`（单点为空回落既有 `cfg.token`，两者皆空不带鉴权头）；业务侧直连 `NetworkInterface::CreateHttp` 调用点归零（白名单=包装实现内部 + 第三方）
  - 输入: application.cc 装配点（约 L407 一带）+ ws_service.cc 令牌来源；输出: 单装配点全消费方生效；不变量: 装配序零改判（AC-50/72 既有断言）、sleep 显式 user_token 经让位规则自动保留；验收点: ↔ AC-93/94；文件范围: 允许 `main/application.cc`、`main/include/application.h`、`components/framework/ws/**`；验证命令: 全树扫描（quickstart §13.2）+ host 单测（T5）+ `idf.py build`
  - 依赖: T1

- [x] T4 服务端：设备凭证分支 + today 设备身份解析——`core/api/auth_middleware.py` 加 §2.3.4 分支（Bearer 非用户 JWT → `AuthManager.verify_token` + `Device-Id` 一致性 → 成功注入 `request["device_id"]`、失败 401 统一体；用户 JWT/白名单/`allow_device_id_only` 零改判）；`core/api/clock_handler.py` `handle_today` 在无 user_id 且有 device_id 时按「设备 → 绑定用户」解析归属用户继续业务（其余路由不动）
  - 输入: moecat-auth server-api §2.3.4 契约 + clock-theme server-api §1.4 授权语义；输出: 设备路由可通过设备身份进 handler；不变量: 统一 401 体结构不变、fail-closed 不放松、`_current_user_id` 兼容路径保留；验收点: ↔ AC-95；文件范围: 允许 `core/api/auth_middleware.py`、`core/api/clock_handler.py`；验证命令: server pytest（T6）
  - 依赖: 无

- [x] T5 测试：host ctest `test/auth/`（AC-91/92/93，测试名带 AC 号）——`AuthHttp` 四态（自动注入/显式让位/关闭开关/空令牌不伪造头，stub Http 捕获头 + 注入 getter）；`DeviceToken` 语义（存储后端注入桩：写入持久化/重启直载/空不覆盖/Clear）；WS 令牌同源回落逻辑
  - 输入: design §7.3 单元层口径；输出: `test/auth/test_auth_http.cc` + `test_device_token.cc`（host CMake + CTest，按 `test/clock` 先例注册 `test/run_all_host_tests.sh`）；不变量: 断言按 AC 判定句、不读 NVS 真件；验收点: ↔ AC-91/92/93；文件范围: 允许 `test/auth/` + host 测试清单；验证命令: quickstart §13.1
  - 依赖: T1

- [x] T6 测试：server pytest 设备凭证分支（AC-95，进程内 aiohttp 不起监听）——设备 token 放行注入 device_id / 校验失败 401 统一体 / 无凭证 401 / 用户 JWT 零回归 / today 设备身份按绑定解析返回业务结果 / today 无绑定设备既有 NO_DEVICE 语义
  - 输入: design §7.3 服务端口径；输出: `tests/test_device_token_middleware.py` 等；不变量: 断言按 AC 判定句；验收点: ↔ AC-95；文件范围: 允许 `xiaozhi-esp32-server/tests/`；验证命令: quickstart §13.3
  - 依赖: T4

- [x] T7 构建 + 收口扫描（AC-94/97）：`idf.py build` 退出码 0；全树 CreateHttp 扫描白名单零命中；既有 host 套件零新增失败
  - 输入: quickstart §13.2/§13.5；输出: 构建与扫描证据；不变量: 既有断言零回归；验收点: ↔ AC-94/97；文件范围: 只读验证（如扫描脚本需扩展则 `test/` 内）；验证命令: quickstart §13.2/§13.5
  - 依赖: T1, T2, T3

- [x] T8 测试：IT-10 QEMU 端到端（AC-96，端口纪律 5590–5599）——本地 stub 服务（OTA 签发同款 HMAC token + today 捕获请求头）+ sdkconfig 覆盖 OTA 指向 stub + QEMU 串口 5595/5597；断言①②③④见 integration-test IP-10；环境不满足如实登记缺口不 SKIP 冒认
  - 输入: integration-test.md IP-10 四条断言；输出: `test/boot/run_device_auth_ut.sh`（gen_qemu_flash 同款镜像合成路径）+ 回填 integration-test.md；不变量: 装配同构声明（OTA 解析-写入与 HTTP 注入两缝真实执行）；验收点: ↔ AC-96；文件范围: 允许 `test/boot/` + 回填 `integration-test.md`；验证命令: quickstart §13.4
  - 依赖: T2, T3, T7

- [x] T9 收尾：spec 状态回填——`spec.md` F-11 各 AC 状态位、`integration-test.md` IT-10 回填、changes.md 状态置已交付、阶段 C 交付闸门（AC 全覆盖 + 集成点全覆盖 + 证据齐备）通过后自动合并主干、清理 worktree、loop-state `codeLocation` 置 merged
  - 输入: 实现轮全绿证据；输出: 状态回填 + 交付归档；不变量: AC 正文零改判（仅状态位）；验收点: ↔ AC-91~97 全集；文件范围: 允许 `specify/spec.md`、`specify/integration-test.md`、`loop-state.json`、`specs/changes/changes.md`；验证命令: 交付闸门核对清单
  - 依赖: T5, T6, T7, T8

可并行组：{T1, T4}（地基与服务端无依赖）；依赖顺序：T1 → {T2, T3, T5} → T7 → T8 → {T6 随 T4} → T9
