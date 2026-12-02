#!/bin/bash
# 任务创建静态检查（2026-10-14 补充，防回归；2026-11-01 扩展 AC-74/AC-75）。
#
# 背景教训：数字人 RenderTask 的 xTaskCreate 返回值无人检查，片内堆不足时静默失败
# （pdFASS），表现为「接管画面日志照打但画面永不动、human 命令全无效」——静默失败
# 比崩溃更难排查。本脚本把两条纪律 + 统一门面收口 + 栈总账固化为可判定检查：
#
#   规则 1（FAIL）：xTaskCreate / xTaskCreatePinnedToCore（不带 WithCaps）的调用
#                   必须检查返回值（50 行内出现 pdPASS / pdTRUE / created 比较），
#                   否则任务创建失败将无人知晓。
#   规则 2（WARN）：栈 > 8KB 且不带 WithCaps 的调用提示考虑 PSRAM 栈（片内紧张
#                   时的优先解法；性能关键路径可保留片内，但须已检查返回值）。
#   规则 3（FAIL，AC-74 收口）：门面外直接系统任务创建接口调用仅允许白名单命中——
#                   白名单 = 统一门面实现(framework/task) + 第三方(78__esp-ml307)
#                   + 静态栈特例(main/ota/ota_service.cc、main/sleep/sleep_audio.cc)
#                   + 测试脚手架(main/test/)；其余产品代码必须经由 Launch 创建，
#                   直接调用即 FAIL（design §5.1 收口判据）。
#   AC-75 栈总账聚合：扫描经门面登记的 TaskSpec 描述符，输出任务名 + 栈表达式报表
#                   （栈预算合计以本报表为准；与 design §5.2 基线对照核验平移）。
#
# 退出码：0=无 FAIL（WARN 不阻塞）；1=存在 FAIL。

set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

fails=0
warns=0

# 门面外直接创建白名单（AC-74 收口判据；其余产品代码须经 Launch）
WHITE_LIST=(
  "components/framework/task/"        # 统一门面实现自身
  "components/78__esp-ml307/"         # 第三方驱动（仅登记不迁移）
  "main/ota/ota_service.cc"           # 静态栈特例（保留静态创建 + 门面登记）
  "main/ota/wake_model_update.cc"     # 静态栈特例（开机片内预留 32KB + 门面登记；读 flash 栈禁 PSRAM/禁回退）
  "main/sleep/sleep_audio.cc"         # 静态栈特例（保留静态创建 + 门面登记）
  "main/music_playback/music_audio_sink.cc"  # 静态栈特例（music-playback T-7，与 sleep_audio 同构：静态创建 + 门面登记）
  "components/board_moe/moe_bluetooth.cc"  # 板级一次性短任务特例（BLUFI 回调上下文隔离，返回值已检查）
  "main/test/"                        # 测试脚手架（合法创建任务）
)

echo "== 任务创建调用点扫描（main/ components/）=="
# 过程替换（非常规管道）：while 循环留在主 shell，fails/warns 计数不丢
while IFS= read -r h; do
    file="${h%%:*}"; rest="${h#*:}"; line="${rest%%:*}"
    [ -f "$file" ] || continue
    # 规则 1：调用点起 50 行内是否有返回值检查
    ctx=$(sed -n "${line},$((line+50))p" "$file" 2>/dev/null)
    if ! echo "$ctx" | grep -qE "pdPASS|pdTRUE|BaseType_t created|created =="; then
        echo "  FAIL  $file:$line 返回值未检查（创建失败将静默）"
        fails=$((fails+1))
        continue
    fi
    # 规则 2：大栈提示（解析形如 "name", 8192*5 或 "name", 6144 的第三参；
    # 第一个 -o 的输出只剩 "name", <stack>，故第二个提取无需行尾锚定）
    stack_expr=$(echo "$h" | grep -oE '"[a-z_]+", *[0-9]+( *\* *[0-9]+)?' | grep -oE '[0-9]+( *\* *[0-9]+)?' | head -1)
    [ -n "$stack_expr" ] || continue
    # awk 计算（保留空格供 NF 判断；"8192 * 5" → 40960，"6144" → 6144）
    val=$(echo "$stack_expr" | awk '{if (NF==3 && $2=="*") print $1*$3; else print $1}')
    if [ -n "$val" ] && [ "$val" -gt 8192 ] 2>/dev/null; then
        echo "  WARN  $file:$line 栈 ${val}B >8KB 且片内分配，评估是否改 WithCaps(SPIRAM)"
        warns=$((warns+1))
    fi
done < <(grep -rn "xTaskCreate\b\|xTaskCreatePinnedToCore\b" main/ components/ \
    --include="*.c" --include="*.cc" 2>/dev/null \
    | grep -v "xTaskCreateWithCaps\|xTaskCreatePinnedToCoreWithCaps\|xTaskCreateStatic\|include\|//" \
    | grep -v "components/78__esp-ml307/" \
    | grep -v "main/test/")

echo
echo "== AC-74 创建点收口扫描（门面外直接调用白名单校验）=="
while IFS= read -r h; do
    file="${h%%:*}"
    hit=0
    for w in "${WHITE_LIST[@]}"; do
        case "$file" in
            "$w"*) hit=1; break;;
        esac
    done
    if [ $hit -eq 0 ]; then
        echo "  FAIL  $h 门面外直接创建（白名单外，须经 framework::task::Launch）"
        fails=$((fails+1))
    fi
done < <(grep -rnE 'xTaskCreate[A-Za-z]*\(' main/ components/ \
    --include="*.c" --include="*.cc" 2>/dev/null \
    | grep -vE 'xTaskCreateWithCaps|xTaskCreatePinnedToCoreWithCaps|xTaskCreateStaticWithCaps')

echo
echo "== AC-75 栈总账聚合（经门面登记的任务描述符）=="
echo "  name                                    stack_expr"
grep -rhoE 'framework::task::TaskSpec [a-zA-Z_0-9]+_spec\{"[^"]+",[^}]*' main/ components/ 2>/dev/null \
    | sed -E 's/.*_spec\{"([^"]+)", *([^,]+).*/\1|\2/' \
    | sort -u \
    | awk -F'|' '{printf "  %-38s %s\n", $1, $2}'

echo
echo "== 规则4：接收任务栈落域（同步读 flash 的接收任务禁用 SPIRAM 栈）=="
# tcp_receive 在其同步回调里派发下行业务 handler（含 littlefs 主题加载 / NVS 读）→
# 关 cache 期间 PSRAM 不可访问，栈必须片内（AGENTS.md 内存与任务栈纪律例外条，
# 2026-11-02 崩溃复盘）。创建调用点把裸 MALLOC_CAP_SPIRAM 当栈 caps 直传即 FAIL。
TCP_CC="components/78__esp-ml307/src/esp/esp_tcp.cc"
if [ -f "$TCP_CC" ]; then
    if grep -n '"tcp_receive"' "$TCP_CC" >/dev/null 2>&1; then
        if grep -A3 '"tcp_receive"' "$TCP_CC" | grep -qE 'MALLOC_CAP_SPIRAM'; then
            echo "  FAIL  $TCP_CC tcp_receive 创建点直传 MALLOC_CAP_SPIRAM——同步读 flash 会触发关 cache 断言（须片内 / kReceiveTaskStackCaps）"
            fails=$((fails+1))
        else
            echo "  OK    tcp_receive 栈未直传 SPIRAM（落片内）"
        fi
    fi
fi

echo
echo "== 规则5：PSRAM 栈任务的交还回调禁读 flash（2026-11-05 崩溃复盘）=="
# 复盘：dhuman 渲染任务栈在 PSRAM（kPsramOnly），其空闲分支同步执行 release_done_cb_
# → App::ResumeAfterDhRelease → ClockApp::Resume() → 时钟皮肤经 littlefs 重载 →
# esp_partition_read 关 cache → esp_task_stack_is_sane_cache_disabled() 断言 → rst:0xc。
# 规则 4 只锁 esp_tcp.cc 的裸 MALLOC_CAP_SPIRAM，未覆盖这条同步回调链，故补三条正向锁。
DH_CC="main/digital_human/digital_human.cc"
APP_CC="main/application.cc"
if [ -f "$DH_CC" ] && grep -q 'kPsramOnly' "$DH_CC"; then
    cb_ctx=$(grep -n -B12 -A3 'cb(arg);' "$DH_CC" 2>/dev/null)
    if echo "$cb_ctx" | grep -qE 'fopen\(|fread\(|theme_load_file\(|Storage::|esp_partition_read\(|GetInt\('; then
        echo "  FAIL  $DH_CC dhuman（PSRAM 栈）交还回调链出现 flash 读，关 cache 会 abort"
        fails=$((fails+1))
    else
        echo "  OK    dhuman（PSRAM 栈）交还回调点未读 flash"
    fi
else
    echo "  OK    dhuman 不再是 kPsramOnly（栈已回片内）"
fi
if grep -qE 'SetReleaseDoneHandler\(&App::ResumeAfterDhRelease' "$APP_CC" 2>/dev/null; then
    echo "  FAIL  $APP_CC 交还回调直接注册 ResumeAfterDhRelease（会读 littlefs）"
    fails=$((fails+1))
else
    echo "  OK    交还回调为纯内存事件桥接（Resume 由 fw_evt 片内栈执行）"
fi
if grep -q 'void App::PostDhReleaseDone' "$APP_CC" 2>/dev/null &&
   grep -q 'kDigitalHumanReleased' "$APP_CC" 2>/dev/null; then
    echo "  OK    交还完成事件链路闭合（桥接投递 + OnEvent 消费）"
else
    echo "  FAIL  $APP_CC 交还完成事件链路缺失（桥接或 OnEvent 消费缺一）"
    fails=$((fails+1))
fi

echo
echo "== 规则6：已登记任务退出前必须注销运行时总账（2026-11-05 真机复盘）=="
# 经 Launch/RegisterTask 登记的任务，自删前若未 UnregisterTask，注册表会永久保留
# 悬垂 TaskHandle_t；TaskMon 的 SampleTask 每周期解引用已释放 TCB → LoadProhibited。
# 只扫描自删点：跨任务删除（vTaskDelete(handle)）由任务侧注销覆盖，删除者不重复判。
# 第三方驱动（外部登记无句柄）与测试脚手架不强制。
for f in $(grep -rlE 'vTaskDelete\((nullptr|NULL)\)' --include=*.cc main components 2>/dev/null); do
    case "$f" in
        main/test/*|components/78__esp-ml307/*|components/framework/task/*) continue ;;
    esac
    grep -qE 'Launch\(|RegisterTask\(' "$f" || continue
    miss=0
    for ln in $(grep -nE 'vTaskDelete\((nullptr|NULL)\)' "$f" | cut -d: -f1); do
        from=$((ln > 8 ? ln - 8 : 1))
        to=$((ln + 2))
        ctx=$(sed -n "${from},${to}p" "$f")
        echo "$ctx" | grep -q 'UnregisterTask(' || miss=$((miss + 1))
    done
    if [ "$miss" -gt 0 ]; then
        echo "  FAIL  $f 有 $miss 处任务退出未注销总账句柄"
        fails=$((fails + 1))
    else
        echo "  OK    $f 任务退出前已注销句柄"
    fi
done

echo
echo "== 规则7：跨任务删除必须走门面 Delete/DeleteWithCaps（2026-11-06 真机复盘）=="
# 复盘：moe_wake（经 Launch 注册、kPsramOnly）在 StopDetection() 里直接
# vTaskDeleteWithCaps(task_) 删除任务，注册表残留悬垂 TaskHandle_t；下一轮
# TaskMon 遍历到该条目即 uxTaskGetStackHighWaterMark(已释放 TCB) → LoadProhibited。
# 规则6 只覆盖自删点（vTaskDelete(nullptr)），跨任务删除是盲区，故补此规则：
# 产品代码禁止裸 vTaskDelete(<handle>) / vTaskDeleteWithCaps(<handle>)，
# 一律改用 framework::task::Delete / DeleteWithCaps（内部严格先注销后删）。
DEL_WHITE_LIST=(
  "components/framework/task/"   # 门面实现自身（Delete/DeleteWithCaps 定义处）
  "components/78__esp-ml307/"    # 第三方驱动：外部登记无句柄、监控不采样
  "main/test/"                   # 测试脚手架
)
while IFS= read -r h; do
    file="${h%%:*}"
    hit=0
    for w in "${DEL_WHITE_LIST[@]}"; do
        case "$file" in "$w"*) hit=1; break;; esac
    done
    [ "$hit" -eq 1 ] && continue
    echo "  FAIL  $h 跨任务删除未走门面 Delete/DeleteWithCaps（注册表残留悬垂句柄）"
    fails=$((fails + 1))
done < <(grep -rnE 'vTaskDelete(WithCaps)?\(' main/ components/ \
    --include="*.c" --include="*.cc" 2>/dev/null \
    | grep -vE 'vTaskDelete\((nullptr|NULL)\)' \
    | grep -vE '^[^:]+:[0-9]+:[[:space:]]*//')

echo
echo "== 规则8：WithCaps 创建的接收任务必须 caps 版删除（2026-11-07 moe 真机复盘）=="
# 复盘：xTaskCreateWithCaps 以静态创建方式从 heap 借栈/TCB，裸 vTaskDelete(NULL) 自删时
# idle 不回收这两块内存 → 每次建连泄漏 16KB 片内栈 + TCB。规则6/7 分别管「注销总账」
# 与「跨任务删除走门面」，都不管删除 API 选择，故补此规则：接收任务文件里出现裸自删
# 即 FAIL，且必须存在 vTaskDeleteWithCaps 路径。注释行不参与判定。
RECV_FILES=("$TCP_CC" "components/78__esp-ml307/src/esp/esp_ssl.cc")
for f in "${RECV_FILES[@]}"; do
    [ -f "$f" ] || continue
    # -H 强制输出文件名前缀（单文件 grep -n 默认不带），否则下方注释排除正则不生效
    bare=$(grep -nHE 'vTaskDelete\((NULL|nullptr)\)' "$f" 2>/dev/null \
        | grep -vE '^[^:]+:[0-9]+:[[:space:]]*(//|\*)')
    if [ -n "$bare" ]; then
        echo "  FAIL  $f 存在裸自删（WithCaps 任务的栈/TCB 会泄漏）：$bare"
        fails=$((fails + 1))
    elif ! grep -q 'vTaskDeleteWithCaps(' "$f"; then
        echo "  FAIL  $f 缺少 vTaskDeleteWithCaps 删除路径"
        fails=$((fails + 1))
    else
        echo "  OK    $f 接收任务走 caps 版删除"
    fi
done

echo
echo "== 规则9：moe_wake 启停互斥与句柄守卫（2026-11-28 真机 eTaskGetState 断言复盘）=="
# 复盘：播报期 tts start → SetPlaying → SyncDetection → MoeWakeDevice::StopDetection
# 里 eTaskGetState(task_) 收到空/悬垂句柄触发 configASSERT(pxTCB) 复位。根因是启停无互斥、
# running_/task_ 撕裂、超时分支只置空不回收。静态锁三条不变量（AC-28）：
#   ① 启停两函数体均进入互斥临界区（xSemaphoreTakeRecursive）
#   ② eTaskGetState 调用前有 task_ != nullptr 守卫
#   ③ 停止分支（含超时路径）走门面回收后 task_ 置空
WAKE_CC="components/board_moe/moe_wake.cc"
if [ -f "$WAKE_CC" ]; then
    if ! grep -q 'xSemaphoreTakeRecursive' "$WAKE_CC"; then
        echo "  FAIL  $WAKE_CC 缺少启停互斥（xSemaphoreTakeRecursive）"
        fails=$((fails + 1))
    else
        echo "  OK    $WAKE_CC 启停互斥在位"
    fi
    if ! grep -q 'if (task_ != nullptr)' "$WAKE_CC"; then
        echo "  FAIL  $WAKE_CC eTaskGetState 前缺少 task_ 非空守卫"
        fails=$((fails + 1))
    else
        echo "  OK    $WAKE_CC task_ 非空守卫在位"
    fi
    if ! grep -q 'framework::task::DeleteWithCaps(task_)' "$WAKE_CC"; then
        echo "  FAIL  $WAKE_CC 停止路径缺少门面回收（DeleteWithCaps）"
        fails=$((fails + 1))
    else
        echo "  OK    $WAKE_CC 停止路径门面回收在位"
    fi
fi

echo
echo "== 规则10：读 flash 的到点分发作业必须走共享 worker 前插投递（2026-11-29 关 cache 断言复盘）=="
# 复盘：alarm_dispatch / reminder_dispatch 原为 kInternalFirst 16KB 短命任务，片内连续块
# 不足时回退 PSRAM；作业内 SendUserText→StartChat→Binding::IsBound 读 NVS 关 cache →
# esp_task_stack_is_sane_cache_disabled 断言复位。修复口径：分发逻辑投递到共享 worker
# 的 20KB 片内静态栈（SubmitUrgent 前插），不得自建 kInternalFirst 短命任务。
for f in main/alarm/alarm_app.cc main/alarm/reminder_app.cc; do
    [ -f "$f" ] || continue
    # 代码行（排除注释）出现以 alarm_dispatch / reminder_dispatch 命名的 TaskSpec 即 FAIL
    bad=$(grep -nHE 'TaskSpec[^;]*"(alarm_dispatch|reminder_dispatch)"' "$f" 2>/dev/null \
        | grep -vE '^[^:]+:[0-9]+:[[:space:]]*(//|\*)')
    if [ -n "$bad" ]; then
        echo "  FAIL  $f 仍自建 kInternalFirst 分发任务（回退 PSRAM 会触发关 cache 断言）：$bad"
        fails=$((fails + 1))
    elif ! grep -q 'SubmitUrgent(' "$f"; then
        echo "  FAIL  $f 缺少共享 worker 前插投递（SubmitUrgent）"
        fails=$((fails + 1))
    else
        echo "  OK    $f 分发走共享 worker 片内静态栈（SubmitUrgent）"
    fi
done

echo
echo "汇总: FAIL=$fails WARN=$warns"
if [ $fails -eq 0 ]; then
    echo "== 任务创建静态检查 PASS（WARN 不阻塞）=="
    exit 0
fi
echo "== 任务创建静态检查 FAIL（$fails 处）=="
exit 1
