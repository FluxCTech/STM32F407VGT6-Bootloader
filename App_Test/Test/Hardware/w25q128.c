#include "w25q128.h"
#include "m_spi.h"
#include "w25q128_ins.h"

static void W25Q128_SendAddress(uint32_t Address)
{
    MySPI_SwapByte((uint8_t)(Address >> 16));
    MySPI_SwapByte((uint8_t)(Address >> 8));
    MySPI_SwapByte((uint8_t)Address);
}

static void W25Q128_WriteEnable(void)
{
    MySPI_Start();
    MySPI_SwapByte(W25Q128_CMD_WRITE_ENABLE);
    MySPI_Stop();
}

static HAL_StatusTypeDef W25Q128_WaitBusy(uint32_t TimeoutMs)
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

/* 调用前，目标区域应已擦除。函数内部按页边界拆分。 */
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

/* 此接口约定传入扇区首地址，例如 0x001000、0x002000。 */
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
        DataArray[i] = MySPI_SwapByte(W25Q128_DUMMY_BYTE);
    }

    MySPI_Stop();
    return HAL_OK;
}

void W25Q128_Init(void)
{
    MySPI_Init();
}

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

    *DID = ((uint16_t)MemotyType << 8) | CapacityCode;
}

