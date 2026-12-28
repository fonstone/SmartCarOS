# SmartCarOs 主机测试。
# 无交叉工具链时，直接用主机 gcc 构建 LIB + BSW + OS 启动/关机内核并运行单元测试。

file(GLOB SMARTCAROS_TEST_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/host/test_*.c"
)

if(NOT SMARTCAROS_TEST_SOURCES)
    message(STATUS "SmartCarOs: no host tests found")
    return()
endif()

set(SMARTCAROS_OS_HOST_SOURCES
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_os_start_and_down_kernel.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_api_osek.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_scheduler.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_sched_partitioned.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_counter.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_alarm.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_schedule_table.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_protection.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_spinlock.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_ioc.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_sched_entry_points.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_tp.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_trace.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_multicore.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_rpc.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_change_context.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_activation_cb.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_mp.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_stack_monitoring.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_dfx.c"
    "${CMAKE_SOURCE_DIR}/pkg/drivers/mmu/Mm_Mmu.c"
    "${CMAKE_SOURCE_DIR}/pkg/drivers/smmu/Mm_Smmu.c"
    "${CMAKE_SOURCE_DIR}/pkg/drivers/mpu/Mm_Mpu.c"
    "${CMAKE_SOURCE_DIR}/pkg/drivers/pmp/Mm_Pmp.c"
)

set(SMARTCAROS_OS_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/host/os_arch
    ${CMAKE_CURRENT_SOURCE_DIR}/host
    ${CMAKE_SOURCE_DIR}/LIB/bmc
    ${CMAKE_SOURCE_DIR}/LIB/MemMap
    ${CMAKE_SOURCE_DIR}/pkg/kernel/oo
    ${CMAKE_SOURCE_DIR}/pkg/std/kernel
    ${CMAKE_SOURCE_DIR}/pkg/drivers/mmu
    ${CMAKE_SOURCE_DIR}/pkg/drivers/smmu
    ${CMAKE_SOURCE_DIR}/pkg/drivers/mpu
    ${CMAKE_SOURCE_DIR}/pkg/drivers/pmp
    ${CMAKE_SOURCE_DIR}/pkg/common/cfg
    ${CMAKE_SOURCE_DIR}/pkg/common/compilers
    ${CMAKE_SOURCE_DIR}/pkg/common/utils
)

add_executable(smartcaros_host_tests
    ${SMARTCAROS_TEST_SOURCES}
    ${SMARTCAROS_OS_HOST_SOURCES}
)
target_include_directories(smartcaros_host_tests PRIVATE
    ${SMARTCAROS_OS_INCLUDE_DIRS}
)
target_link_libraries(smartcaros_host_tests PRIVATE smartcaros_bsw)
target_compile_features(smartcaros_host_tests PRIVATE c_std_99)

add_test(NAME smartcaros_host_tests COMMAND smartcaros_host_tests)

# Multicore host suite: same host arch shim but with the 3-core OSEE config
# injected before the single-core ee_oscfg.h guard.
set(SMARTCAROS_MC_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/mc/test_os_multicore.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_os_start_and_down_kernel.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_api_osek.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_scheduler.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_sched_partitioned.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_multicore.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_rpc.c"
    "${CMAKE_SOURCE_DIR}/pkg/kernel/oo/ee_oo_sched_entry_points.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_change_context.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_activation_cb.c"
    "${CMAKE_SOURCE_DIR}/pkg/std/kernel/ee_std_stack_monitoring.c"
)

add_executable(smartcaros_multicore_tests ${SMARTCAROS_MC_SOURCES})
target_include_directories(smartcaros_multicore_tests PRIVATE
    ${SMARTCAROS_OS_INCLUDE_DIRS}
)
if(MSVC)
    target_compile_options(smartcaros_multicore_tests PRIVATE
        /FI${CMAKE_CURRENT_SOURCE_DIR}/mc/ee_oscfg.h)
else()
    target_compile_options(smartcaros_multicore_tests PRIVATE
        -include ${CMAKE_CURRENT_SOURCE_DIR}/mc/ee_oscfg.h)
endif()
target_compile_features(smartcaros_multicore_tests PRIVATE c_std_99)

add_test(NAME smartcaros_multicore_tests COMMAND smartcaros_multicore_tests)
