#include "xmodem_crc.h"
#include "uart.h"
#include "usart.h"

/* 通过 USART1 发送一个协议控制字节，返回 HAL 发送状态。 */
HAL_StatusTypeDef Boot_XmSend(uint8_t value)
{
    return HAL_UART_Transmit(&huart1, &value, 1U, 100U);
}

/* timeoutMs 是整次读取的时限。DMA 在中断里持续接收。 */
HAL_StatusTypeDef Boot_XmRead(uint8_t *dst, uint16_t size, uint32_t timeoutMs)
{
    uint32_t start = HAL_GetTick();
    uint16_t count = 0U;

    while (count < size)
    {
        if (BootUart_HasError() != 0U)
        {
            return HAL_ERROR;
        }

        /* 将新到的数据追加到已读部分之后，直到凑齐请求的长度。 */
        count += BootUart_Read(dst + count, (uint16_t)(size - count));

        if ((count < size) && ((HAL_GetTick() - start) >= timeoutMs))
        {
            return HAL_TIMEOUT;
        }
    }

    return HAL_OK;
}

uint16_t Boot_XmCrc16(const uint8_t *data, uint16_t length)
{
    uint16_t crc = 0U;
    uint16_t i;
    uint8_t bit;

    for (i = 0U; i < length; i++)
    {
        /* 先将当前字节并入余数高八位，再按多项式 0x1021 逐位更新。 */
        crc ^= (uint16_t)((uint16_t)data[i] << 8);

        for (bit = 0U; bit < 8U; bit++)
        {
            if ((crc & 0x8000U) != 0U)
            {
                crc = (uint16_t)((crc << 1) ^ 0x1021U);
            }
            else
            {
                crc = (uint16_t)(crc << 1);
            }
        }
    }

    return crc;
}


