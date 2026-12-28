#include "crc.h"

/* CRC16 MODBUS查找表 */

static const uint16_t Table[16] =
{
    0x0000, 0xCC01, 0xD801, 0x1400,
    0xF001, 0x3C00, 0x2800, 0xE401,
    0xA001, 0x6C00, 0x7800, 0xB401,
    0x5000, 0x9C01, 0x8801, 0x4400
};

/**
 * @brief CRC16 MODBUS校验
 *
 * @param Data   待校验数据
 * @param Length 数据长度
 *
 * @return CRC16校验结果
 */
uint16_t Class_CRC::Modbus_CRC16(
    const uint8_t *Data,
    uint16_t Length)
{
    /* CRC初始值 */
    uint16_t crc = 0xFFFFU;

    for(uint16_t i = 0; i < Length; ++i)
    {
        /* 当前字节参与校验 */
        crc ^= Data[i];

        /* 处理低4位 */
        crc = (crc >> 4) ^ Table[crc & 0x0FU];

        /* 处理剩余4位 */
        crc = (crc >> 4) ^ Table[crc & 0x0FU];
    }

    return crc;
}
