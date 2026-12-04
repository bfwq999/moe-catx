# test/reset — device-reset 上报策略 host 单测（20261202_device-info-align）
cmake_minimum_required(VERSION 3.16)
project(reset_host_tests C CXX)
enable_testing()
get_filename_component(TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${TEST_DIR}/../.. ABSOLUTE)
if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)
add_executable(test_reset_report_policy
    ${TEST_DIR}/test_reset_report_policy.cc
    ${PROJ_ROOT}/main/reset/reset_report_policy.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_reset_report_policy PRIVATE ${UNITY_SRC} ${PROJ_ROOT}/main/reset/include)
target_compile_options(test_reset_report_policy PRIVATE -Wall -Wextra)
add_test(NAME test_reset_report_policy COMMAND test_reset_report_policy)
