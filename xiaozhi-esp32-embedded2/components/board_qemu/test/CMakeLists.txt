# board_qemu/test/display_flush — QEMU 显示设备送显优化 UT（design §19.4，idf.py ut 直跑）。
#
# 在 QEMU 目标**真实运行** QemuDisplayDevice，断言 FlushFrameRect 只推舞台子矩形、
# FlushFrame 仍整屏（送显数据量 466²→360² 降约 40% 的板级落点，DEC-13）。
# 无需真机、无需图形窗口：FlushFrameRect→TriggerFlush 同步记录子矩形即返回，面板送显的
# busy-wait（draw_bitmap 等 QEMU 取帧）在独立送显任务（core1），不阻塞本 UT 主任务。
#
# 跑法（官方栈）：idf.py ut  （构建 UT 固件 → Espressif QEMU 启动 → Unity 断言 → 退出码判定）
idf_component_register(
    SRCS "test_display_flush.cc" "test_codec.cc" "test_brightness.cc" "test_wake.cc"
    INCLUDE_DIRS "."
    REQUIRES unity board_qemu framework wake_word
)
