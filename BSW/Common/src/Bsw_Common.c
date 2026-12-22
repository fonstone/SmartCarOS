/**
 * @file    Bsw_Common.c
 * @brief   SmartCarOs BSW common utility implementation.
 */

#include "Bsw_Common.h"

#define LIB_START_SEC_CODE
#include "Lib_MemMap.h"

uint8 Bsw_Crc8(const uint8 *data, uint32 length)
{
    uint8 crc = 0xFFU;
    uint32 i;
    uint8 bit;

    if (data == NULL_PTR) {
        return 0U;
    }
    for (i = 0U; i < length; ++i) {
        crc = (uint8)(crc ^ data[i]);
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x80U) != 0U) {
                crc = (uint8)((uint8)(crc << 1U) ^ 0x2FU);
            } else {
                crc = (uint8)(crc << 1U);
            }
        }
    }
    return (uint8)(crc ^ 0xFFU);
}

uint16 Bsw_Crc16(const uint8 *data, uint32 length)
{
    uint16 crc = 0xFFFFU;
    uint32 i;
    uint8 bit;

    if (data == NULL_PTR) {
        return 0U;
    }
    for (i = 0U; i < length; ++i) {
        crc = (uint16)(crc ^ ((uint16)data[i] << 8U));
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x8000U) != 0U) {
                crc = (uint16)((uint16)(crc << 1U) ^ 0x1021U);
            } else {
                crc = (uint16)(crc << 1U);
            }
        }
    }
    return crc;
}

uint32 Bsw_Crc32(const uint8 *data, uint32 length)
{
    uint32 crc = 0xFFFFFFFFUL;
    uint32 i;
    uint8 bit;

    if (data == NULL_PTR) {
        return 0UL;
    }
    for (i = 0U; i < length; ++i) {
        crc ^= (uint32)data[i];
        for (bit = 0U; bit < 8U; ++bit) {
            if ((crc & 0x01UL) != 0UL) {
                crc = (uint32)((crc >> 1U) ^ 0xEDB88320UL);
            } else {
                crc = (uint32)(crc >> 1U);
            }
        }
    }
    return (uint32)(crc ^ 0xFFFFFFFFUL);
}

uint16 Bsw_Swap16(uint16 value)
{
    return (uint16)((uint16)(value >> 8U) | (uint16)(value << 8U));
}

uint32 Bsw_Swap32(uint32 value)
{
    return ((value & 0x000000FFUL) << 24U) |
           ((value & 0x0000FF00UL) << 8U) |
           ((value & 0x00FF0000UL) >> 8U) |
           ((value & 0xFF000000UL) >> 24U);
}

uint16 Bsw_ReadBe16(const uint8 *data)
{
    if (data == NULL_PTR) {
        return 0U;
    }
    return (uint16)(((uint16)data[0] << 8U) | (uint16)data[1]);
}

uint32 Bsw_ReadBe32(const uint8 *data)
{
    if (data == NULL_PTR) {
        return 0UL;
    }
    return ((uint32)data[0] << 24U) |
           ((uint32)data[1] << 16U) |
           ((uint32)data[2] << 8U) |
           (uint32)data[3];
}

uint16 Bsw_ReadLe16(const uint8 *data)
{
    if (data == NULL_PTR) {
        return 0U;
    }
    return (uint16)((uint16)data[0] | ((uint16)data[1] << 8U));
}

uint32 Bsw_ReadLe32(const uint8 *data)
{
    if (data == NULL_PTR) {
        return 0UL;
    }
    return (uint32)data[0] |
           ((uint32)data[1] << 8U) |
           ((uint32)data[2] << 16U) |
           ((uint32)data[3] << 24U);
}

void Bsw_WriteBe16(uint8 *data, uint16 value)
{
    if (data == NULL_PTR) {
        return;
    }
    data[0] = (uint8)((value >> 8U) & 0xFFU);
    data[1] = (uint8)(value & 0xFFU);
}

void Bsw_WriteBe32(uint8 *data, uint32 value)
{
    if (data == NULL_PTR) {
        return;
    }
    data[0] = (uint8)((value >> 24U) & 0xFFU);
    data[1] = (uint8)((value >> 16U) & 0xFFU);
    data[2] = (uint8)((value >> 8U) & 0xFFU);
    data[3] = (uint8)(value & 0xFFU);
}

void Bsw_WriteLe16(uint8 *data, uint16 value)
{
    if (data == NULL_PTR) {
        return;
    }
    data[0] = (uint8)(value & 0xFFU);
    data[1] = (uint8)((value >> 8U) & 0xFFU);
}

void Bsw_WriteLe32(uint8 *data, uint32 value)
{
    if (data == NULL_PTR) {
        return;
    }
    data[0] = (uint8)(value & 0xFFU);
    data[1] = (uint8)((value >> 8U) & 0xFFU);
    data[2] = (uint8)((value >> 16U) & 0xFFU);
    data[3] = (uint8)((value >> 24U) & 0xFFU);
}

uint32 Bsw_AlignUp(uint32 value, uint32 alignment)
{
    uint32 remainder;

    if (alignment == 0U) {
        return value;
    }
    remainder = value % alignment;
    if (remainder == 0U) {
        return value;
    }
    return (uint32)(value + (alignment - remainder));
}

uint32 Bsw_ClampU32(uint32 value, uint32 minValue, uint32 maxValue)
{
    if (value < minValue) {
        return minValue;
    }
    if (value > maxValue) {
        return maxValue;
    }
    return value;
}

sint32 Bsw_ClampS32(sint32 value, sint32 minValue, sint32 maxValue)
{
    if (value < minValue) {
        return minValue;
    }
    if (value > maxValue) {
        return maxValue;
    }
    return value;
}

uint32 Bsw_LinearInterpolate(uint32 x, uint32 x0, uint32 y0,
                             uint32 x1, uint32 y1)
{
    sint64 result;

    if (x1 == x0) {
        return y0;
    }
    if (x <= x0) {
        return y0;
    }
    if (x >= x1) {
        return y1;
    }
    result = (sint64)y0 +
             (((sint64)x - (sint64)x0) * ((sint64)y1 - (sint64)y0)) /
             ((sint64)x1 - (sint64)x0);
    return (uint32)result;
}

uint32 Bsw_FirstOrderFilter(uint32 previous, uint32 input,
                            uint8 alphaPercent)
{
    uint32 alpha = (alphaPercent > 100U) ? 100U : (uint32)alphaPercent;

    if (alpha == 0U) {
        return input;
    }
    if (alpha >= 100U) {
        return previous;
    }
    return (uint32)((((uint64)previous * (uint64)alpha) +
                     ((uint64)input * (uint64)(100U - alpha))) /
                    (uint64)100U);
}

#define LIB_STOP_SEC_CODE
#include "Lib_MemMap.h"
