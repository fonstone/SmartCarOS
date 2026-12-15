/**
 * @file    Os_MemMap.h
 * @brief   Cortex-M memory-map compatibility wrapper.
 *
 * Architecture/SoC sources use the AUTOSAR-style OS_START_SEC_* /
 * OS_STOP_SEC_* markers.  The repository's section backend is
 * LIB/MemMap/Lib_MemMap.h; this header maps the OS markers onto it.
 * It is intentionally re-includable (no include guard) because MemMap
 * headers are included once per START/STOP pair.
 */

#if defined(OS_START_SEC_CODE)
#undef OS_START_SEC_CODE
#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"
#undef LIB_START_SEC_CODE
#elif defined(OS_STOP_SEC_CODE)
#undef OS_STOP_SEC_CODE
#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
#undef LIB_STOP_SEC_CODE
#elif defined(OS_START_SEC_CONST)
#undef OS_START_SEC_CONST
#define LIB_START_SEC_CONST
#include "Lib_MemMap.h"
#undef LIB_START_SEC_CONST
#elif defined(OS_STOP_SEC_CONST)
#undef OS_STOP_SEC_CONST
#define LIB_STOP_SEC_CONST
#include "Lib_MemMap.h"
#undef LIB_STOP_SEC_CONST
#elif defined(OS_START_SEC_VAR)
#undef OS_START_SEC_VAR
#define LIB_START_SEC_VAR
#include "Lib_MemMap.h"
#undef LIB_START_SEC_VAR
#elif defined(OS_STOP_SEC_VAR)
#undef OS_STOP_SEC_VAR
#define LIB_STOP_SEC_VAR
#include "Lib_MemMap.h"
#undef LIB_STOP_SEC_VAR
#elif defined(OS_START_SEC_VAR_NOINIT)
#undef OS_START_SEC_VAR_NOINIT
#define LIB_START_SEC_VAR_NOINIT
#include "Lib_MemMap.h"
#undef LIB_START_SEC_VAR_NOINIT
#elif defined(OS_STOP_SEC_VAR_NOINIT)
#undef OS_STOP_SEC_VAR_NOINIT
#define LIB_STOP_SEC_VAR_NOINIT
#include "Lib_MemMap.h"
#undef LIB_STOP_SEC_VAR_NOINIT
#endif
