# SmartCarOs HDSC HC32F4xx Cortex-M SoC platform files.
set(SMARTCAROS_SOC hc32f4xx)

target_sources(smartcaros_soc_${SMARTCAROS_SOC} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_soc_init.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_tim_soc_internal.c
)

target_include_directories(smartcaros_soc_${SMARTCAROS_SOC} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../..
)

target_compile_definitions(smartcaros_soc_${SMARTCAROS_SOC} PUBLIC
    OS_EE_ARCH_CORTEX_M_HC32F4XX=1
    OSEE_CORTEX_M_HC32F4XX=1
)
