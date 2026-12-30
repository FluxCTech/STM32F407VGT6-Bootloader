#ifndef __W25Q128_H
#define __W25Q128_H

#include <stdint.h>
#include "main.h"
#include <string.h>

/* 轮询忙标志，达到毫秒时限时返回 HAL_TIMEOUT。 */
HAL_StatusTypeDef W25Q128_WaitBusy(uint32_t TimeoutMs);
/* 初始化外部 Flash 使用的软件 SPI 总线。 */
void W25Q128_Init(void);
/* 将厂商号写入 MID，存储器类型和容量代码写入 DID。 */
void W25Q128_ReadID(uint8_t *MID, uint16_t *DID);
/* 从 Address 起读取 Count 字节到 DataArray。 */
HAL_StatusTypeDef W25Q128_ReadData(uint32_t Address,
                                   uint8_t *DataArray,
                                   uint32_t Count);
/* 擦除一个 4 KiB 扇区，Address 必须为扇区首地址。 */
HAL_StatusTypeDef W25Q128_SectorErase(uint32_t Address);
/* 擦除一个 64 KiB 块，Address 必须为块首地址。 */
HAL_StatusTypeDef W25Q128_BlockErase(uint32_t Address);
/* 将 Count 字节按页编程到外部 Flash，目标区域由调用方预先擦除。 */
HAL_StatusTypeDef W25Q128_Write(uint32_t Address,
                                const uint8_t *DataArray,
                                uint32_t Count);


#endif
