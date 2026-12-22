/**
 * @file    Bsw_Common.h
 * @brief   SmartCarOs BSW common utilities: bit operations, CRC, endian,
 *          alignment and math helpers.
 */

#ifndef BSW_COMMON_H
#define BSW_COMMON_H

#include "Std_Types.h"
#include "Bsw_Config.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef SET_BIT
#define SET_BIT(reg, bit)       ((reg) |= (uint32)(1UL << (bit)))
#endif
#ifndef CLR_BIT
#define CLR_BIT(reg, bit)       ((reg) &= ~(uint32)(1UL << (bit)))
#endif
#ifndef GET_BIT
#define GET_BIT(reg, bit)       ((((reg) >> (bit)) & 1UL) != 0UL)
#endif
#ifndef BIT_MASK
#define BIT_MASK(width)         ((width) >= 32U ? 0xFFFFFFFFUL : \
                                 ((1UL << (width)) - 1UL))
#endif

/** @brief CRC-8, polynomial 0x2F, initial 0xFF, final XOR 0xFF. */
uint8 Bsw_Crc8(const uint8 *data, uint32 length);
/** @brief CRC-16/CCITT-FALSE, polynomial 0x1021, initial 0xFFFF. */
uint16 Bsw_Crc16(const uint8 *data, uint32 length);
/** @brief CRC-32/ISO-HDLC, reflected polynomial 0xEDB88320. */
uint32 Bsw_Crc32(const uint8 *data, uint32 length);

uint16 Bsw_Swap16(uint16 value);
uint32 Bsw_Swap32(uint32 value);
uint16 Bsw_ReadBe16(const uint8 *data);
uint32 Bsw_ReadBe32(const uint8 *data);
uint16 Bsw_ReadLe16(const uint8 *data);
uint32 Bsw_ReadLe32(const uint8 *data);
void Bsw_WriteBe16(uint8 *data, uint16 value);
void Bsw_WriteBe32(uint8 *data, uint32 value);
void Bsw_WriteLe16(uint8 *data, uint16 value);
void Bsw_WriteLe32(uint8 *data, uint32 value);

uint32 Bsw_AlignUp(uint32 value, uint32 alignment);
uint32 Bsw_ClampU32(uint32 value, uint32 minValue, uint32 maxValue);
sint32 Bsw_ClampS32(sint32 value, sint32 minValue, sint32 maxValue);
uint32 Bsw_LinearInterpolate(uint32 x, uint32 x0, uint32 y0,
                             uint32 x1, uint32 y1);
uint32 Bsw_FirstOrderFilter(uint32 previous, uint32 input,
                            uint8 alphaPercent);

#ifdef __cplusplus
}
#endif

#endif /* BSW_COMMON_H */
