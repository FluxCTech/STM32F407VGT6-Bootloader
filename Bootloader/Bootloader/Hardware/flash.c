#include "flash.h"

/* STM32F407VGT6 内部 Flash 配置 */
#define STM32_FLASH_START_ADDR     0x08000000UL
#define STM32_FLASH_END_ADDR       0x08100000UL
#define STM32_FLASH_SECTOR_NUM     12U

/**
 * @brief  检查 Flash 地址范围
 */
static uint8_t Flash_CheckAddress(uint32_t Address, uint32_t Length)
{
    uint64_t EndAddress;

    if (Length == 0U)
    {
        return 0U;
    }

    /* 使用 64 位计算区间末端，避免地址和长度相加时发生 32 位回绕。 */
    EndAddress = (uint64_t)Address + Length;

    if ((Address < STM32_FLASH_START_ADDR) ||
        (EndAddress > STM32_FLASH_END_ADDR))
    {
        return 0U;
    }

    return 1U;
}

/* 擦写成功后刷新已启用的缓存，使后续访问取得更新后的内容。 */
static void Flash_InvalidateCache(void)
{
    /* 刷新数据 Cache */
    if (READ_BIT(FLASH->ACR, FLASH_ACR_DCEN) != RESET)
    {
        __HAL_FLASH_DATA_CACHE_DISABLE();
        __HAL_FLASH_DATA_CACHE_RESET();
        __HAL_FLASH_DATA_CACHE_ENABLE();
    }

    /* 刷新指令 Cache */
    if (READ_BIT(FLASH->ACR, FLASH_ACR_ICEN) != RESET)
    {
        __HAL_FLASH_INSTRUCTION_CACHE_DISABLE();
        __HAL_FLASH_INSTRUCTION_CACHE_RESET();
        __HAL_FLASH_INSTRUCTION_CACHE_ENABLE();
    }
}

/**
 * @brief  擦除内部 Flash 指定扇区
 * @param  Start 起始扇区号（0~11）
 * @param  Num   擦除扇区数量
 * @retval HAL_OK / HAL_ERROR
 */
HAL_StatusTypeDef STM32_EraseFlash(uint16_t Start, uint16_t Num)
{
	FLASH_EraseInitTypeDef EraseInit;
    HAL_StatusTypeDef Status;
    uint32_t SectorError = 0xFFFFFFFFU;

    /* 检查扇区参数 */
    if ((Num == 0U) || (Start >= STM32_FLASH_SECTOR_NUM) || ((uint32_t)Start + Num > STM32_FLASH_SECTOR_NUM))
    {
        return HAL_ERROR;
    }

    /* 解锁 Flash */
    if (HAL_FLASH_Unlock() != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* 清除 Flash 错误标志 */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP   |
                           FLASH_FLAG_OPERR |
                           FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR |
                           FLASH_FLAG_PGPERR |
                           FLASH_FLAG_PGSERR);

    /* 配置擦除参数 */
    EraseInit.TypeErase    = FLASH_TYPEERASE_SECTORS;
    EraseInit.Banks        = FLASH_BANK_1;
    EraseInit.Sector       = Start;
    EraseInit.NbSectors    = Num;
    EraseInit.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    /* 执行扇区擦除 */
    Status = HAL_FLASHEx_Erase(&EraseInit, &SectorError);

    /* 重新锁定 Flash */
    HAL_FLASH_Lock();

    if ((Status != HAL_OK) || (SectorError != 0xFFFFFFFFU))
    {
        return HAL_ERROR;
    }

    Flash_InvalidateCache();

    return HAL_OK;	
	
}

HAL_StatusTypeDef STM32_WriteFlash(uint32_t Saddr, const uint32_t *Wdata, uint32_t Wnum)
{
    HAL_StatusTypeDef Status = HAL_OK;
    uint32_t i;
    uint32_t WriteData;
    uint32_t WordCount;

    /* 参数检查 */
    if ((Wdata == NULL) || (Wnum == 0U))
    {
        return HAL_ERROR;
    }

    /* 地址必须4字节对齐，长度必须是4的倍数 */
    if (((Saddr & 0x03U) != 0U) ||
        ((Wnum & 0x03U) != 0U))
    {
        return HAL_ERROR;
    }

    /* 检查 Flash 地址范围 */
    if (Flash_CheckAddress(Saddr, Wnum) == 0U)
    {
        return HAL_ERROR;
    }

    /* 接口传入字节数，内部编程循环按 32 位字计数。 */
    WordCount = Wnum / 4U;

    /* 检查目标区域是否已经擦除 */
    for (i = 0U; i < WordCount; i++)
    {
        if (*(volatile uint32_t *)(Saddr + i * 4U) != 0xFFFFFFFFU)
        {
            return HAL_ERROR;
        }
    }

    /* 解锁 Flash */
    if (HAL_FLASH_Unlock() != HAL_OK)
    {
        return HAL_ERROR;
    }

    /* 清除 Flash 错误标志 */
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP   |
                           FLASH_FLAG_OPERR |
                           FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR |
                           FLASH_FLAG_PGPERR |
                           FLASH_FLAG_PGSERR);

    /* 连续按 WORD（32位）写入 */
    for (i = 0U; i < WordCount; i++)
    {
        WriteData = Wdata[i];

        /* 全 FF 数据无需编程 */
        if (WriteData != 0xFFFFFFFFU)
        {
            Status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD,
                                       Saddr,
                                       WriteData);

            if (Status != HAL_OK)
            {
                break;
            }
        }

        /* 写入校验 */
        if (*(volatile uint32_t *)Saddr != WriteData)
        {
            Status = HAL_ERROR;
            break;
        }

        /* 地址递增4字节 */
        Saddr += 4U;
    }

    /* 锁定 Flash */
    HAL_FLASH_Lock();

    /* 刷新 Flash Cache */
    if (Status == HAL_OK)
    {
        Flash_InvalidateCache();
    }

    return Status;	
}
