# test/ota_upgrade — ota F-7 维护帧载荷/版本判定 host 单测（20261202_device-info-align）
cmake_minimum_required(VERSION 3.16)
project(ota_upgrade_host_tests C CXX)
enable_testing()

get_filename_component(TEST_DIR ${CMAKE_CURRENT_LIST_DIR} ABSOLUTE)
get_filename_component(PROJ_ROOT ${TEST_DIR}/../.. ABSOLUTE)
if(DEFINED ENV{IDF_PATH})
    set(IDF_PATH $ENV{IDF_PATH})
else()
    set(IDF_PATH "/home/leiyf/.espressif/v6.0.2/esp-idf")
endif()
set(UNITY_SRC ${IDF_PATH}/components/unity/unity/src)

add_executable(test_ota_report_policy
    ${TEST_DIR}/test_ota_report_policy.cc
    ${PROJ_ROOT}/main/ota/ota_report_policy.cc
    ${UNITY_SRC}/unity.c
)
target_include_directories(test_ota_report_policy PRIVATE ${UNITY_SRC} ${PROJ_ROOT}/main/ota/include)
target_compile_options(test_ota_report_policy PRIVATE -Wall -Wextra)
add_test(NAME test_ota_report_policy COMMAND test_ota_report_policy)
