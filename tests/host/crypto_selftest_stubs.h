/**
 * @file    crypto_selftest_stubs.h
 * @brief   密码栈主机自检桩的共享状态声明。
 */

#ifndef CRYPTO_SELFTEST_STUBS_H
#define CRYPTO_SELFTEST_STUBS_H

#include "Std_Types.h"
#include "ComStack_Types.h"

extern uint32 g_detCount;
extern uint32 g_nvmWriteCount;

extern uint8  g_lastSecOCFrame[64];
extern uint16 g_lastSecOCLength;
extern uint32 g_pduRTxCount;

extern uint8  g_comRxData[64];
extern uint16 g_comRxLength;
extern uint32 g_comRxCount;
extern PduIdType g_comRxPduId;

/** @brief 清空 NvM 模拟块，用于构造"首次上电"场景。 */
void HostStubs_ResetNvm(void);

#endif /* CRYPTO_SELFTEST_STUBS_H */
