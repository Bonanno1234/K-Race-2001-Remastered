cmake_minimum_required(VERSION 3.22.1)
project("krace2001" C)

set(CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../switch_nx/src")

add_library(krace2001 SHARED
    krace_jni.c
    ${CORE_DIR}/z80.c
    ${CORE_DIR}/ay8910.c
    ${CORE_DIR}/lzhuf.c
    ${CORE_DIR}/krace_hw.c
)

target_include_directories(krace2001 PRIVATE ${CORE_DIR})
target_link_libraries(krace2001 m log)
