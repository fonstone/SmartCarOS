# SmartCarOs NXP S32K3xx Cortex-M multicore SoC platform files.
set(SMARTCAROS_SOC s32k3xx)

target_sources(smartcaros_soc_${SMARTCAROS_SOC} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_soc_init.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_stm_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_mc_me_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_mc_cgm_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_mc_rgm_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_mscm_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_sema42_soc_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_mc_signal_soc_hal_internal.c
    ${CMAKE_CURRENT_SOURCE_DIR}/ee_cortex_m_mc_soc_internal.c
)

target_include_directories(smartcaros_soc_${SMARTCAROS_SOC} PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../../..
)

target_compile_definitions(smartcaros_soc_${SMARTCAROS_SOC} PUBLIC
    OS_EE_ARCH_CORTEX_M_S32K3XX=1
    OSEE_CORTEX_M_S32K3XX=1
)
