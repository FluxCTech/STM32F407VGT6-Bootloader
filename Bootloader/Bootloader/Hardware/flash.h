#ifndef __FLASH_H
#define __FLASH_H

/* 内部 Flash 接口：擦除按扇区计数，写入按字节计数。 */
#include "main.h"

/**
 * @brief  擦除内部 Flash 指定扇区
 * @param  Start 起始扇区号（0~11）
 * @param  Num   擦除扇区数量
 * @retval HAL_OK / HAL_ERROR
 */
HAL_StatusTypeDef STM32_EraseFlash(uint16_t Start, uint16_t Num);

/**
 * @brief  向内部 Flash 连续写入数据
 * @param  Saddr Flash 起始地址（4字节对齐）
 * @param  Wdata 数据缓冲区（uint32_t）
 * @param  Wnum  写入字节数（必须为4的倍数）
 * @retval HAL_OK / HAL_ERROR
 */
HAL_StatusTypeDef STM32_WriteFlash(uint32_t Saddr,
                                   const uint32_t *Wdata,
                                   uint32_t Wnum);

#endif
