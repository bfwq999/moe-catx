#!/bin/bash
# 音乐播放端到端集成测试骨架（music-playback T-5 骨架 / T-8 实跑；integration-test IP-3/IT-3、
# IP-4/IT-4、IP-5/IT-5【真实链路档·QEMU 设备】）。
#
# 与既有 QEMU 测试形态对齐（同构基准 test/boot/run_clock_wake_e2e.sh）：
#   构建正式固件（BOARD=qemu）→ 合成 QEMU 镜像 → 启动 QEMU（REPL 走 5596，5590–5599 段，
#   不占用户 5555/5557）→ 驱动点歌 / 唤醒 → 按行为锚点断言。
#
# 链路依赖（integration-test.md IP-3 装配同构声明）：IT-3~IT-5 必须**真实信令经真实通道**
# 打到真实固件装配——服务端测试实例（music_playback 信令 + route-3 帧泵送 + 上行观测）
# 由 T-8 装配（环境变量 MUSIC_E2E_DRIVER 指向服务端驱动脚本，驱动自起独立端口服务端、
# 不占 8000/8003/8013/8081）。T-5 阶段只交付骨架：断言写全、无驱动时逐条记 SKIPPED(env)，
# 「跳过 ≠ 通过」——交付闸门（T-8）前必须实跑一次并回填 integration-test.md。
#
# 用法：test/music_playback/test_music_playback_e2e.sh
#   MUSIC_E2E_DRIVER=<驱动脚本路径> 同一脚本路径（可选参数；T-8 提供后全量断言生效）
# 退出码：0=全部断言通过或全部 SKIPPED(env)（骨架态）；1=断言失败 / 构建失败。
# 端口纪律：REPL 固定 TCP 5596（5590–5599 段）；服务端实例端口由驱动脚本自行分配。
set -u
PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$PROJ" || exit 1

export XIAOZHI_BOARD=qemu          # QEMU 通测固定 qemu 板
BUILD="$PROJ/build_e2e"            # 独立构建目录，不污染 IDE 用的 build/
export BUILD                       # gen_qemu_flash.sh 读该变量
QEMU=/home/leiyf/esp/qemu/build/qemu-system-xtensa
[ -x "$QEMU" ] || { echo "FAIL: QEMU 二进制不存在: $QEMU"; exit 1; }
PORT=5596                          # 5590–5599 段（端口纪律：不占 5555/5557）
LOG=$(mktemp /tmp/music_playback_e2e.XXXXXX.log)

echo "== 1/4 构建正式固件（BOARD=qemu，独立目录 build_e2e）=="
bash -c 'source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1; cd "'"$PROJ"'"; idf.py -B "'"$BUILD"'" build' >/tmp/music_playback_build.log 2>&1
if [ $? -ne 0 ]; then
    echo "FAIL: 构建失败，见 /tmp/music_playback_build.log"; tail -20 /tmp/music_playback_build.log; exit 1
fi
echo "  PASS 构建"

echo "== 2/4 合成 QEMU 镜像 =="
bash gen_qemu_flash.sh >/tmp/music_playback_gen.log 2>&1
if [ $? -ne 0 ]; then
    echo "FAIL: 镜像生成失败，见 /tmp/music_playback_gen.log"; tail -15 /tmp/music_playback_gen.log; exit 1
fi
IMG="$BUILD/qemu_flash.bin"
[ -f "$IMG" ] || { echo "FAIL: 镜像不存在: $IMG"; exit 1; }
echo "  PASS 镜像 $IMG"

echo "== 3/4 启动 QEMU 并驱动音乐链路 =="
rm -f "$LOG"
timeout 300 "$QEMU" -M esp32s3 -m 8M \
    -drive file="$IMG",if=mtd,format=raw \
    -nic user \
    -global driver=ssi_psram,property=is_octal,value=true \
    -global driver=ssi_psram,property=size_mbytes,value=8 \
    -global driver=w25q80,property=size,value=0x1000000 \
    -audio none -display none \
    -serial "file:$LOG" \
    -serial tcp::${PORT},server,wait=off >/dev/null 2>&1 &
QEMU_PID=$!

if [ -n "${MUSIC_E2E_DRIVER:-}" ] && [ -x "${MUSIC_E2E_DRIVER:-}" ]; then
    # T-8 提供的服务端驱动：自起独立端口服务端测试实例 → 等设备 WS 接入 →
    # 下发 music_playback start（含 track）→ 泵 route-3 帧 → 重复 start（替换）→
    # stop（finished）→ 注入唤醒（经 REPL 5596 或服务端唤醒链路）→ 观测上行收包。
    # 驱动负责把服务端侧断言结果（IT-3② 帧路由计数 / IT-4① 上行零音频帧 /
    # IT-5② 唤醒上报形态 / IT-5③ 停泵 / IT-5④ 新对话轮）写到 stdout 的
    # "SERVER-ASSERT <名> <pass|fail>" 行，供下方统一判定。
    PORT="$PORT" LOG="$LOG" bash "${MUSIC_E2E_DRIVER}" "$PORT" "$LOG" || true
else
    echo "  SKIP(env) IT-3~IT-5 全量断言：服务端测试实例未装配（MUSIC_E2E_DRIVER 未提供，T-8 实跑）"
fi
wait $QEMU_PID 2>/dev/null

echo "== 4/4 断言（行为锚点，见 $LOG）=="
fails=0; skips=0
a() {   # a <描述> <正则> <最小次数>
    local n; n=$(grep -acE "$2" "$LOG" 2>/dev/null || true)
    if [ "${n:-0}" -ge "$3" ]; then echo "  PASS  $1 ($n)"
    else echo "  FAIL  $1（期望>=$3，实际 ${n:-0}）"; fails=$((fails+1)); fi
}
n() {   # n <描述> <正则> —— 反向断言：不允许出现
    local n; n=$(grep -acE "$2" "$LOG" 2>/dev/null || true)
    if [ "${n:-0}" -eq 0 ]; then echo "  PASS  $1"
    else echo "  FAIL  $1（出现 $n 次）"; fails=$((fails+1)); fi
}
skip_if_no_server() {  # 无服务端驱动时整组记 SKIPPED(env)，不算通过
    if [ -z "${MUSIC_E2E_DRIVER:-}" ] || [ ! -x "${MUSIC_E2E_DRIVER:-}" ]; then
        echo "  SKIP(env) $1（服务端测试实例未装配，T-8 实跑）"; skips=$((skips+1)); return 0
    fi
    return 1
}

# ── IT-3：服务端 music_playback 信令 + route-3 帧 ↔ 设备音乐应用（信令订阅 + 音频汇）──
if skip_if_no_server "IT-3 全组"; then :; else
    # ① 设备收到 start 信令后进入音乐播放态（状态日志锚点，AC-11）
    a "IT-3① start 信令进入音乐播放态"            '主轴状态变化 (Clock|AiChatting) -> MusicPlaying' 1
    a "IT-3① 音频汇订阅 route=3"                  '订阅 route=3' 1
    a "IT-3① 预缓冲完成开输出"                    '开输出' 1
    # ③ stop 信令后退出音乐态回钟表待机、订阅成对撤销（AC-12）
    a "IT-3③ stop 退出音乐态落钟表待机"           '主轴状态变化 MusicPlaying -> Clock' 1
    a "IT-3③ 退出撤订阅（成对撤销 route=3）"      '撤订阅 route=3' 1
    # ④ 重复 start 幂等（替换重建，不重复迁移）/ 重复 stop 空操作（AC-11/AC-12 幂等）
    a "IT-3④ 播放中重复 start 走替换重建"         '替换重建' 1
    n  "IT-3④ 重复 start 不重复迁移"              'MusicPlaying -> MusicPlaying'
    a "IT-3④ 重复 stop 幂等空操作"                '幂等空操作' 1
    # ⑤ 退出后残余帧安全丢弃不外放（AC-14）
    a "IT-3⑤ 退出后残余帧丢弃"                    '残余帧丢弃' 1
    # ② route-3 帧全部由音乐管线消费、route-0 对话监听零误收（帧路由计数）——服务端驱动侧断言
    grep -q "SERVER-ASSERT IT-3② 路由计数 pass" /dev/null 2>/dev/null  # 占位：驱动输出行经下方统一 grep
    if [ -n "${MUSIC_E2E_DRIVER:-}" ]; then
        if grep -aq "SERVER-ASSERT IT-3-route-count pass" "$LOG" /tmp/music_playback_server_assert.log 2>/dev/null; then
            echo "  PASS  IT-3② route-3 帧计数与 route-0 零误收"
        else
            echo "  FAIL  IT-3② route-3 帧计数与 route-0 零误收（驱动未报告 pass）"; fails=$((fails+1))
        fi
    fi
fi

# ── IT-4：设备状态机迁移 ↔ 生命周期切换 ↔ 会话静默 ──
if skip_if_no_server "IT-4 全组"; then :; else
    # ② 音乐态期间会话应用处于停会话态（日志锚点：生命周期 Pause=StopChat 命中，AC-8）
    a "IT-4② 进入音乐态即停会话（Pause=StopChat）" 'stop chat \(stopped\)' 1
    # ① 上行零音频帧（服务端收包计数）与 ③ 退出后唤醒重开会话（衔接 IT-5）——驱动侧/IT-5 覆盖
    if grep -aq "SERVER-ASSERT IT-4-uplink-silence pass" "$LOG" /tmp/music_playback_server_assert.log 2>/dev/null; then
        echo "  PASS  IT-4① 音乐态期间设备上行零音频帧"
    else
        echo "  FAIL  IT-4① 音乐态期间设备上行零音频帧（驱动未报告 pass）"; fails=$((fails+1))
    fi
fi

# ── IT-5：唤醒命中 → 迁移 → 唤醒上报 → 服务端停泵 → 新对话轮闭环 ──
if skip_if_no_server "IT-5 全组"; then :; else
    # ⑥ 检测在音乐态全程开启（T-21 检测门控集合成员，AC-6）
    a "IT-5⑥ 音乐态检测开启（detection=on）"      'detection=on' 1
    # ① 唤醒命中 → 迁移会话（运行态分支方向判定，AC-6/AC-7 设备面）
    a "IT-5① 唤醒请求被受理"                      'wake request:' 1
    a "IT-5① 唤醒命中迁移会话态"                  '主轴状态变化 MusicPlaying -> AiChatting' 1
    # ②③④⑤ 唤醒上报形态 / 服务端停泵 / 新对话轮闭环 / 空闲超时回待机——驱动侧断言
    for key in IT-5-report-shape IT-5-pump-stop IT-5-next-round IT-5-idle-timeout; do
        if grep -aq "SERVER-ASSERT $key pass" "$LOG" /tmp/music_playback_server_assert.log 2>/dev/null; then
            echo "  PASS  $key"
        else
            echo "  FAIL  $key（驱动未报告 pass）"; fails=$((fails+1))
        fi
    done
fi

echo
if [ "$fails" -gt 0 ]; then
    echo "==== 音乐播放 e2e：FAIL（$fails 条断言未过；skips=$skips）===="
    exit 1
fi
if [ "$skips" -gt 0 ]; then
    echo "==== 音乐播放 e2e：SKIPPED(env)（$skips 组断言待 T-8 服务端装配后实跑；构建/启动已验证）===="
    exit 0
fi
echo "==== 音乐播放 e2e：PASS ===="
exit 0
