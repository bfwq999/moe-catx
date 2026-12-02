#!/bin/bash
# 保持 WSLg PulseServer 常活，避免空闲挂起导致 QEMU(-audio pa) 连不上、没声音。
#
# 原理：WSLg 的 PulseServer 在没有任何活跃音频客户端时会空闲挂起，
# 再次访问即 Connection failure: Timeout。本脚本常驻一条静音流
# （往默认 sink 灌零样本，volume=0，不扰民），使 PulseServer 始终有连接，
# 同时也周期性 pactl 探活，断开就重连。
#
# 用法：
#   ./keep_audio_alive.sh        # 前台运行（Ctrl+C 退出）
#   ./keep_audio_alive.sh &      # 后台运行
#   ./keep_audio_alive.sh stop   # 停止后台实例

PID_FILE=/tmp/keep_audio_alive.pid

if [ "$1" = "stop" ]; then
    if [ -f "$PID_FILE" ]; then
        kill "$(cat "$PID_FILE")" 2>/dev/null && echo "stopped."
        rm -f "$PID_FILE"
    else
        echo "not running."
    fi
    exit 0
fi

# 若已有实例在跑，不重复启动
if [ -f "$PID_FILE" ] && kill -0 "$(cat "$PID_FILE")" 2>/dev/null; then
    echo "already running (pid $(cat "$PID_FILE"))."
    exit 1
fi
echo $$ > "$PID_FILE"

SINK="${PULSE_SINK:-RDPSink}"
RATE=44100
CH=2

cleanup() {
    [ -n "$PACAT_PID" ] && kill "$PACAT_PID" 2>/dev/null
    rm -f "$PID_FILE"
    exit 0
}
trap cleanup INT TERM

echo "keep_audio_alive: 常驻静音流 -> sink=$SINK (Ctrl+C 停止)"

while true; do
    # 周期探活：PulseServer 是否可达
    if ! PULSE_SERVER=unix:/mnt/wslg/PulseServer pactl info >/dev/null 2>&1; then
        echo "$(date '+%H:%M:%S') PulseServer 不可达，等 2s 重试..."
        sleep 2
        continue
    fi

    # 开一条静音流：写零样本，volume 设为 0（绝对静音，不扰民）
    # 用 yes + head 产生无限 0x00 字节流喂给 pacat
    ( yes '' | tr '\n' '\0' ) 2>/dev/null | \
        PULSE_SERVER=unix:/mnt/wslg/PulseServer \
        pacat --playback --raw --format=s16le --rate=$RATE --channels=$CH \
              --device="$SINK" --volume=0 \
        >/dev/null 2>&1 &
    PACAT_PID=$!

    echo "$(date '+%H:%M:%S') 静音流已建立 (pid=$PACAT_PID)，保活中..."

    # 等它掉线或 60s 探活一次
    LAST=$(date +%s)
    while kill -0 "$PACAT_PID" 2>/dev/null; do
        NOW=$(date +%s)
        if [ $((NOW - LAST)) -ge 60 ]; then
            # 周期探活，确保 PulseServer 仍响应
            PULSE_SERVER=unix:/mnt/wslg/PulseServer pactl stat >/dev/null 2>&1 || break
            LAST=$NOW
        fi
        sleep 2
    done

    # 流断开，清理后重连
    kill "$PACAT_PID" 2>/dev/null
    echo "$(date '+%H:%M:%S') 静音流断开，重建中..."
    sleep 1
done
