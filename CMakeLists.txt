# SmartCarOs 顶层构建。
#
# 目标：
#  - LIB：libc(qn_*)、BMC、MemMap
#  - BSW：服务层/通信栈/网络管理/诊断/存储/安全/标定监控
#  - tests/host：主机 gcc 单元测试（不依赖交叉工具链）
#
# OS 内核仍由 ERIKA make（mk/）构建；本文件只负责可移植的 LIB/BSW 与主机验证。

cmake_minimum_required(VERSION 3.16)

project(SmartCarOs
    VERSION 3.0.0
    DESCRIPTION "SmartCarOs - AUTOSAR-compatible automotive embedded platform"
    LANGUAGES C ASM
)

option(SMARTCAROS_BUILD_TESTS "Build host unit tests" ON)
option(SMARTCAROS_BUILD_BSW "Build BSW stack" ON)
option(SMARTCAROS_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wshadow -Wconversion)
    if(SMARTCAROS_WARNINGS_AS_ERRORS)
        add_compile_options(-Werror)
    endif()
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

add_subdirectory(LIB)

if(SMARTCAROS_BUILD_BSW)
    add_subdirectory(BSW)
endif()

if(SMARTCAROS_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
