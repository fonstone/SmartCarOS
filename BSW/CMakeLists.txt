# SmartCarOs BSW 构建。
#
# 使用通配收集所有模块，新增模块无需修改本文件：
#   BSW/<cluster>/<Module>/api/*.h
#   BSW/<cluster>/<Module>/src/*.c

file(GLOB_RECURSE SMARTCAROS_BSW_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/Common/src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/*/*/src/*.c"
)

file(GLOB SMARTCAROS_BSW_API_DIRS LIST_DIRECTORIES true CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*/*/api"
)

if(NOT SMARTCAROS_BSW_SOURCES)
    message(WARNING "SmartCarOs: no BSW sources found under ${CMAKE_CURRENT_SOURCE_DIR}")
endif()

# 可裁剪：按路径正则筛选模块，例如 "BSW/(com|can)/"。
set(SMARTCAROS_BSW_MODULE_FILTER "" CACHE STRING
    "Optional regex to include only matching BSW module paths")
if(NOT SMARTCAROS_BSW_MODULE_FILTER STREQUAL "")
    list(FILTER SMARTCAROS_BSW_SOURCES INCLUDE REGEX
         "${SMARTCAROS_BSW_MODULE_FILTER}")
endif()

add_library(smartcaros_bsw STATIC ${SMARTCAROS_BSW_SOURCES})

target_include_directories(smartcaros_bsw
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/Common/api
        ${SMARTCAROS_BSW_API_DIRS}
)

target_link_libraries(smartcaros_bsw
    PUBLIC
        smartcaros_libc
        smartcaros_bmc
        smartcaros_memmap
)

target_compile_features(smartcaros_bsw PUBLIC c_std_99)

# BSW 大量使用 AUTOSAR 风格显式窄化，关闭 conversion 告警噪声。
if(NOT MSVC)
    target_compile_options(smartcaros_bsw PRIVATE -Wno-conversion)
endif()

set_target_properties(smartcaros_bsw PROPERTIES
    OUTPUT_NAME smartcaros_bsw
)
