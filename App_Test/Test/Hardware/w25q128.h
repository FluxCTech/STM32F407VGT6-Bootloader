#ifndef __W25Q128_H
#define __W25Q128_H

#include <stdint.h>
#include "main.h"
#include <string.h>

void W25Q128_Init(void);
void W25Q128_ReadID(uint8_t *MID, uint16_t *DID);
HAL_StatusTypeDef W25Q128_ReadData(uint32_t Address,
                                   uint8_t *DataArray,
                                   uint32_t Count);
HAL_StatusTypeDef W25Q128_SectorErase(uint32_t Address);
HAL_StatusTypeDef W25Q128_Write(uint32_t Address,
                                const uint8_t *DataArray,
                                uint32_t Count);


#endif
