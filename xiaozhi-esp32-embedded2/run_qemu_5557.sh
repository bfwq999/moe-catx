#!/bin/bash
# 自举：被 `bash run_qemu_5557.sh` 直接执行时 $0 是脚本名，会导致内部 `source activate_idf`
# 的 is_sourced 检测误判为「未被 source」而 exit 1（整脚本被杀、QEMU 起不来）。用 exec -a bash
# 把 $0 设为 bash，使 source 检测通过。被 `source` 调用时 $0 已是 bash，本分支跳过。
if [ "${0##*/}" != "bash" ] && [ "${0##*/}" != "-bash" ] && [ "${0##*/}" != "sh" ]; then
    exec -a bash "$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/$(basename "${BASH_SOURCE[0]}")" "$@"
fi
# 复用持久化镜像启动 QEMU（不再重新 merge -> storage 已预格式化，干净挂载、资产持久）。
#
# 关键：用 idf.py qemu --flash-file 指定已生成的 qemu_flash.bin，
# 这样 idf.py 不会重新 merge（否则 storage 又变回 0xFF 未格式化、噪声重现）。
#
# 用法：./run_qemu_5557.sh   （首次使用前先 ./gen_qemu_flash.sh）
set -e

PROJ="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"   # 工程根 = 本脚本所在目录（不写死绝对路径）
BUILD=${BUILD:-$PROJ/build-qemu}   # 默认对齐 -B build-qemu 构建产物（含诊断镜像）
cd "$PROJ"
# shellcheck disable=SC1091
source /home/leiyf/.espressif/tools/activate_idf_v6.0.2.sh >/dev/null 2>&1

if [ ! -f "$BUILD/qemu_flash.bin" ]; then
  echo "qemu_flash.bin 不存在，请先运行 ./gen_qemu_flash.sh"
  exit 1
fi

# 与 IDE 的 idf.qemuExtraArgs 保持一致（仅复用镜像，不再重新 merge）。
# 串口映射（specs/qemu design §1.3）：第 1 个 -serial = guest UART0（console，系统日志）
# → tcp::5555；第 2 个 -serial = guest UART1（控制台 REPL）→ tcp::5557。
# 两个都必须给：只给 5557 时 UART1 无 chardev（REPL 输入输出被丢弃）、5557 反被 UART0 日志占用。
# -m 8M（对齐真实 MOE-CAT XD 硬件 N16R8 的 8MB PSRAM；板级 board_moe 即 8MB）：esp32s3 QEMU 下 guest 内存即 PSRAM 容量。
# 内部 SRAM 为 esp32s3 芯片固定 512KB（非 -m 控制，已与真机一致）。
# 历史：此前为绕开数字人 OOM 临时调大到 16M（8M 时 framework/LVGL/EAF + 数字人常驻占满，PSRAM FREE 仅 ~1.05MB → OOM）；
# 现还原 8M 以贴近真机，数字人占用仍属「精简数字人占用 / 接管时释放前台内存」的治本项，不在本改动范围。
#
# ===== 音频后端选择（修复 WSL 下 QEMU 实时播放卡顿）=====
# WSLg 在 Linux 侧只暴露 PulseAudio 套接字（/mnt/wslg/PulseServer），没有 pipewire 守护进程，
# 因此 QEMU 唯一可用的实时后端是 pa，而 pa 走 WSLg 的 pulse 兼容层易缓冲欠载 → 播放卡顿/被阻塞。
# 根因：QEMU 自带的 pa 实时调度（mixeng/rate/voice-timer）在 WSLg 下时序抖动 → 可闻卡顿；
# 且 play ring 被拉空时填静音（qemu_audio_out_cb），进一步表现为断裂。
# 对策：QEMU_AUDIO 环境变量切换：
#   pipe （默认）卡仍用 pa（麦克风走 pa 正常采集；pa 播放被设备模型静音仅"保活"，避免 WSLg 卡死），
#                    同时设备模型把播放 PCM 镜像到命名管道（QEMU_AUDIO_FIFO），由后台 paplay 实时读播。
#                    绕开 QEMU 自带 pa 实时调度的抖动——paplay 是行为良好的 pulse 客户端，线性播放不抖；
#                    管道以 O_NONBLOCK 打开，paplay 跟不上时直接丢弃（"卡顿时丢弃声音"）。实时、无卡顿、麦可用。
#   pa   纯 pa 实时播放（对比用）；已加 out.fixed-settings=on 抑制重采样抖动。WSLg 下仍可能偶发卡顿。
#   wav  guest 输出落盘 /tmp/qemu_out.wav（无实时；会话后 paplay/ffplay 播放，比特精确，适合纯 TTS 对比）。
#   none 完全静音（仅跑逻辑/送显验证）。
# 注：pipe/pa 模式都保留麦克风采集（in 通道），可正常实时对话触发 TTS。
QEMU_PLAYER_PID=
trap 'kill "$QEMU_PLAYER_PID" 2>/dev/null' EXIT

# 检测宿主是否有可用的 PulseAudio 播放后端（供 pipe/pa 模式判断是否需回退 wav）。
# 若不可达，QEMU 的 `-audio pa` 后端 AUD_open_out 会失败 → 播放 ring 无人消费 →
# 固件侧持续丢块（"下行音频写出失败超限"）。回退 wav 落盘可保证 ring 被消费、链路完整。
pulse_reachable() {
  # 优先实测连通性：socket 文件存在 ≠ 守护进程真在响应（守护已死/无响应时
  # 仅看文件存在会误判为"可达"，导致 -audio pa 实际打开失败、ring 永不被消费、
  # 固件侧持续丢块"声音总是被跳过"）。pactl 能拿到 info 才说明真可用。
  if command -v pactl >/dev/null 2>&1; then
    pactl info >/dev/null 2>&1 && return 0
  fi
  # 退路 1：WSLg 暴露的 PulseAudio 兼容套接字（WSL 下常无 pactl，依赖套接字存在性）
  [ -S /mnt/wslg/PulseServer ] && return 0
  # 退路 2：标准 PulseAudio native socket（仅当上面 pactl 不可用时的兜底，可能误判）
  local sock="${XDG_RUNTIME_DIR:-/run/user/$(id -u)}/pulse/native"
  [ -S "$sock" ] && return 0
  return 1
}

case "${QEMU_AUDIO:-pipe}" in
  pipe)
    # 无可用 PulseAudio 时 `-audio pa` 打开失败、ring 不消费；自动回退 wav 落盘保证链路完整。
    if ! pulse_reachable; then
      AUDIO="-audio wav,path=/tmp/qemu_out.wav"
      echo "[audio] 模式=wav（自动回退：未检测到 PulseAudio，保证播放 ring 被消费、固件不丢块；"
      echo "         会话后验证：paplay -p --rate=16000 --channels=1 /tmp/qemu_out.wav）"
    else
      FIFO=/tmp/qemu_audio.fifo
      rm -f "$FIFO"; mkfifo -m 666 "$FIFO"
      # 必须在 QEMU 打开 FIFO 写端之前启动读端：QEMU 设备模型以 O_NONBLOCK 打开不会阻塞，
      # 但 paplay 先就绪可保证首帧不丢。
      paplay --raw --format=s16le --rate=16000 --channels=1 "$FIFO" >/dev/null 2>&1 &
      QEMU_PLAYER_PID=$!
      export QEMU_AUDIO_FIFO="$FIFO"   # 通知 QEMU 设备模型把播放镜像到此管道
      # 卡仍用 pa：麦克风采集正常；pa 播放被设备模型静音保活；真实声音经管道由 paplay 播。
      AUDIO="-audio pa,in.frequency=16000,in.channels=1,in.latency=200000,out.frequency=16000,out.channels=1,out.latency=200000,out.fixed-settings=on"
      echo "[audio] 模式=pipe：QEMU 播放镜像→命名管道，paplay 实时读播（绕开 QEMU 抖动 pa 调度）。"
      echo "         麦克风仍走 pa 正常可用；pa 播放被静音仅保活。停止 QEMU 后管道 EOF，paplay 自动退出。"
    fi
    ;;
  wav)
    AUDIO="-audio wav,path=/tmp/qemu_out.wav"
    echo "[audio] 模式=wav：guest 输出落盘 /tmp/qemu_out.wav（无实时播放；会话后执行："
    echo "         paplay -p --rate=16000 --channels=1 /tmp/qemu_out.wav   或   ffplay -ar 16000 -ac 1 /tmp/qemu_out.wav）"
    ;;
  pa)
    # 同上：无可用 PulseAudio 时回退 wav，避免 ring 不消费导致固件丢块。
    if ! pulse_reachable; then
      AUDIO="-audio wav,path=/tmp/qemu_out.wav"
      echo "[audio] 模式=wav（自动回退：未检测到 PulseAudio，保证播放 ring 被消费、固件不丢块；"
      echo "         会话后验证：paplay -p --rate=16000 --channels=1 /tmp/qemu_out.wav）"
    else
      AUDIO="-audio pa,in.frequency=16000,in.channels=1,out.frequency=16000,out.channels=1,in.latency=200000,out.latency=200000,out.fixed-settings=on"
      echo "[audio] 模式=pa：实时 PulseAudio 播放（WSLg 下仍可能偶发卡顿，fixed-settings=on 已尽量抑制）"
    fi
    ;;
  none)
    AUDIO="-audio none"
    echo "[audio] 模式=none：静音（仅逻辑/送显验证）"
    ;;
  *)
    echo "未知 QEMU_AUDIO=${QEMU_AUDIO}，回退到 wav"
    AUDIO="-audio wav,path=/tmp/qemu_out.wav"
    ;;
esac

# REPL 断线可重连代理（tools/repl_proxy.py）：用户仍连 5557，代理在 5557 接用户、
# 以持久连接桥接 QEMU。QEMU 的 UART1 改为 client 模式连代理 5556（reconnect 保证常驻），
# 使 guest UART1 在 QEMU 整个生命周期内始终是"已连接"态，规避 QEMU tcp serial 断线后
# guest 侧 VFS 不复位的坑（表现为"启动中能进、断开后再连卡住"）。
# 内部端口约定：5555=UART0 日志(QEMU server)、5556=QEMU↔代理 内部、5557=用户 REPL 入口(代理 server)。
EXTRA="-m 8M -machine esp32s3 -nic user,hostfwd=tcp::8088-:80 -global driver=ssi_psram,property=is_octal,value=true -global driver=ssi_psram,property=size_mbytes,value=8 -global driver=w25q80,property=size,value=0x1000000 ${AUDIO} -serial tcp::5555,server,wait=off -serial tcp:127.0.0.1:5556,reconnect=2"

# 启动 REPL 断线可重连代理（先于 QEMU，QEMU 以 client 连其 5556；即便代理晚起，QEMU reconnect 也会重试）。
python3 "$PROJ/tools/repl_proxy.py" &
REPL_PROXY_PID=$!
# 覆盖上面的 EXIT trap，一并回收代理进程（QEMU_PLAYER_PID 在音频分支定义，可能为空，无害）。
trap 'kill "$QEMU_PLAYER_PID" "$REPL_PROXY_PID" 2>/dev/null' EXIT

idf.py qemu --flash-file "$BUILD/qemu_flash.bin" --qemu-extra-args "$EXTRA -display none"
