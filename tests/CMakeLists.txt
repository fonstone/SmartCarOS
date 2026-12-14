# SmartCarOs 主机测试。
#
# 无交叉工具链时，直接用主机 gcc 构建 LIB + BSW 并运行单元测试。

file(GLOB SMARTCAROS_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/host/test_*.c"
)

if(NOT SMARTCAROS_TEST_SOURCES)
    message(STATUS "SmartCarOs: no host tests found")
    return()
endif()

add_executable(smartcaros_host_tests ${SMARTCAROS_TEST_SOURCES})
target_include_directories(smartcaros_host_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/host
)
target_link_libraries(smartcaros_host_tests PRIVATE smartcaros_bsw)
target_compile_features(smartcaros_host_tests PRIVATE c_std_99)

add_test(NAME smartcaros_host_tests COMMAND smartcaros_host_tests)
