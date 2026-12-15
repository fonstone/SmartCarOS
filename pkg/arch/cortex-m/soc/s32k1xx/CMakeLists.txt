# SmartCarOs NXP S32K1xx Cortex-M SoC platform files.
set(SMARTCAROS_SOC s32k1xx)

target_sources(smartcaros_soc_${SMARTCAROS_SOC} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_soc_init.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_ftm_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_wdog_soc_internal.c
)

target_include_directories(smartcaros_soc_${SMARTCAROS_SOC} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../..
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../
)

target_compile_definitions(smartcaros_soc_${SMARTCAROS_SOC} PUBLIC
    OS_EE_ARCH_CORTEX_M_S32K1XX=1
    OSEE_CORTEX_M_S32K1XX=1
)
