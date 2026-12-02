# 打包往返（IT-7 / UT-40）驱动：先跑**生产者**（python 侧的 build_clock_theme.pack_container）
# 产出 CLKP 容器，再跑**消费者**（C++ 侧的 clock_container.h 解析器）校验。
# 任一侧非零退出 ⇒ ctest 判失败（不做"读源码关键词"式的假通过）。
#
# 入参（-D）：PY=python 解释器 / SCRIPT=夹具生成脚本 / TOOL=C++ 校验程序 / OUT=临时容器路径

if(NOT DEFINED PY OR NOT DEFINED SCRIPT OR NOT DEFINED TOOL OR NOT DEFINED OUT)
    message(FATAL_ERROR "缺少入参：需 -DPY=... -DSCRIPT=... -DTOOL=... -DOUT=...")
endif()

execute_process(COMMAND "${PY}" "${SCRIPT}" "${OUT}"
                RESULT_VARIABLE gen_res
                OUTPUT_VARIABLE gen_out
                ERROR_VARIABLE gen_err)
if(NOT gen_res EQUAL 0)
    message("---- 生产者输出 ----\n${gen_out}\n${gen_err}")
    message(FATAL_ERROR "生产者产出失败（退出码 ${gen_res}）")
endif()
message("---- 生产者输出 ----\n${gen_out}")

execute_process(COMMAND "${TOOL}" "${OUT}"
                RESULT_VARIABLE chk_res
                OUTPUT_VARIABLE chk_out
                ERROR_VARIABLE chk_err)
message("---- 消费者输出 ----\n${chk_out}\n${chk_err}")
if(NOT chk_res EQUAL 0)
    message(FATAL_ERROR "消费者校验失败（退出码 ${chk_res}）")
endif()

message(STATUS "打包往返校验通过（生产者 → 消费者 契约一致）")
