#include "w25q128.h"
#include "m_spi.h"
#include "w25q128_ins.h"
#include "uart.h"

/// @brief 发送 W25Q128 地址
/// @param Address  地址
static void W25Q128_SendAddress(uint32_t Address)
{
    MySPI_SwapByte((uint8_t)(Address >> 16));
    MySPI_SwapByte((uint8_t)(Address >> 8));
    MySPI_SwapByte((uint8_t)Address);
}

/// @brief 使能 W25Q128 写入
/// @param  None
static void W25Q128_WriteEnable(void)
{
    MySPI_Start();
    MySPI_SwapByte(W25Q128_CMD_WRITE_ENABLE);
    MySPI_Stop();
}

/// @brief 等待 W25Q128 忙状态结束
/// @param TimeoutMs  超时时间，单位毫秒
/// @return HAL_StatusTypeDef
HAL_StatusTypeDef W25Q128_WaitBusy(uint32_t TimeoutMs)
{
    uint32_t StartTick = HAL_GetTick();
    HAL_StatusTypeDef Result = HAL_OK;

    MySPI_Start();
    MySPI_SwapByte(W25Q128_CMD_READ_STATUS1);

    while ((MySPI_SwapByte(W25Q128_DUMMY_BYTE) & W25Q128_BUSY_MASK) != 0u)
    {
        if ((HAL_GetTick() - StartTick) >= TimeoutMs)
        {
            Result = HAL_TIMEOUT;
            break;
        }
    }

    MySPI_Stop();  // 正常完成和超时退出都释放 CS
    return Result;
}

/// @brief 写入 W25Q128 数据
/// @param Address  起始地址
/// @param DataArray  数据缓冲区
/// @param Count  数据字节数
/// @return HAL_StatusTypeDef
HAL_StatusTypeDef W25Q128_Write(uint32_t Address,
                                const uint8_t *DataArray,
                                uint32_t Count)
{
    if (Count == 0u)
    {
        return HAL_OK;
    }

    if ((DataArray == NULL) || (Address >= W25Q128_SIZE_BYTES) ||
        (Count > W25Q128_SIZE_BYTES - Address))
    {
        return HAL_ERROR;
    }

    while (Count > 0u)
    {
        /* 单次页编程不能跨页，从当前页剩余空间和待写长度中取较小值。 */
        uint32_t PageRemain = W25Q128_PAGE_SIZE - (Address % W25Q128_PAGE_SIZE);
        uint32_t WriteCount = (Count < PageRemain) ? Count : PageRemain;

        W25Q128_WriteEnable();

        MySPI_Start();
        MySPI_SwapByte(W25Q128_CMD_PAGE_PROGRAM);
        W25Q128_SendAddress(Address);

        for (uint32_t i = 0u; i < WriteCount; i++)
        {
            MySPI_SwapByte(DataArray[i]);
        }

        MySPI_Stop();

        HAL_StatusTypeDef Result = W25Q128_WaitBusy(W25Q128_PROGRAM_TIMEOUT_MS);
        if (Result != HAL_OK)
        {
            return Result;
        }

        Address   += WriteCount;  // 下一批数据的 Flash 地址
        DataArray += WriteCount;  // 下一批数据在 RAM 中的位置
        Count     -= WriteCount;  // 剩余待写字节数
    }

    return HAL_OK;
}

/// @brief 擦除 W25Q128 扇区
/// @param Address  扇区首地址
/// @return HAL_StatusTypeDef
HAL_StatusTypeDef W25Q128_SectorErase(uint32_t Address)
{
    if ((Address >= W25Q128_SIZE_BYTES) ||
        ((Address % W25Q128_SECTOR_SIZE) != 0u))
    {
        return HAL_ERROR;
    }

    W25Q128_WriteEnable();

    MySPI_Start();
    MySPI_SwapByte(W25Q128_CMD_SECTOR_ERASE);
    W25Q128_SendAddress(Address);
    MySPI_Stop();

    return W25Q128_WaitBusy(W25Q128_ERASE_TIMEOUT_MS);
}

/* 按 64 KiB 块擦除固件区域。 */
HAL_StatusTypeDef W25Q128_BlockErase(uint32_t Address)
{
    if ((Address > W25Q128_SIZE_BYTES - W25Q128_BLOCK_SIZE) ||
        ((Address % W25Q128_BLOCK_SIZE) != 0U))
    {
        return HAL_ERROR;
    }

    W25Q128_WriteEnable();
    MySPI_Start();
    MySPI_SwapByte(W25Q128_CMD_BLOCK_ERASE);
    W25Q128_SendAddress(Address);
    MySPI_Stop();

    return W25Q128_WaitBusy(W25Q128_BLOCK_ERASE_TIMEOUT_MS);
}

/// @brief 读取 W25Q128 数据
/// @param Address  起始地址
/// @param DataArray  数据缓冲区
/// @param Count  数据字节数
/// @return HAL_StatusTypeDef
HAL_StatusTypeDef W25Q128_ReadData(uint32_t Address,
                                   uint8_t *DataArray,
                                   uint32_t Count)
{
    if (Count == 0u)
    {
        return HAL_OK;
    }

    if ((DataArray == NULL) || (Address >= W25Q128_SIZE_BYTES) ||
        (Count > W25Q128_SIZE_BYTES - Address))
    {
        return HAL_ERROR;
    }

    MySPI_Start();
    MySPI_SwapByte(W25Q128_CMD_READ_DATA);
    W25Q128_SendAddress(Address);

    for (uint32_t i = 0u; i < Count; i++)
    {
        /* 发送占位字节以产生时钟，同时从 MISO 读取一个数据字节。 */
        DataArray[i] = MySPI_SwapByte(W25Q128_DUMMY_BYTE);
    }

    MySPI_Stop();
    return HAL_OK;
}

/// @brief 初始化 W25Q128
/// @param  None
void W25Q128_Init(void)
{
    MySPI_Init();
}

/// @brief 读取 W25Q128 的 JEDEC ID
/// @param MID  模型 ID
/// @param DID  容量 ID
void W25Q128_ReadID(uint8_t *MID, uint16_t *DID)
{
    uint8_t MemotyType;
    uint8_t CapacityCode;

    MySPI_Start();
    MySPI_SwapByte(W25Q128_JEDEC_ID);

    *MID = MySPI_SwapByte(W25Q128_DUMMY_BYTE);
    MemotyType = MySPI_SwapByte(W25Q128_DUMMY_BYTE);
    CapacityCode = MySPI_SwapByte(W25Q128_DUMMY_BYTE);
    MySPI_Stop();

    /* 将存储器类型放在高字节，容量代码放在低字节。 */
    *DID = ((uint16_t)MemotyType << 8) | CapacityCode;
}

