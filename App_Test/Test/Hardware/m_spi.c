#include "m_spi.h"
#include "main.h"

static void MySPI_W_SS(uint8_t BitValue)
{
    HAL_GPIO_WritePin(SS_GPIO_Port, SS_Pin, (GPIO_PinState)BitValue);
} 

static void MySPI_W_SCK(uint8_t BitValue)
{
    HAL_GPIO_WritePin(SLK_GPIO_Port, SLK_Pin, (GPIO_PinState)BitValue);
}

static void MySPI_W_MOSI(uint8_t BitValue)
{
    HAL_GPIO_WritePin(MOSI_GPIO_Port, MOSI_Pin, (GPIO_PinState)BitValue);
}

static uint8_t MySPI_R_MISO(void)
{
    return HAL_GPIO_ReadPin(MISO_GPIO_Port, MISO_Pin);
}
   
void MySPI_Init(void)
{
    MySPI_W_SS(1U);
    MySPI_W_SCK(0U);
}

void MySPI_Start(void)
{
    MySPI_W_SS(0U);
}

void MySPI_Stop(void)
{
    MySPI_W_SS(1U);
}

uint8_t MySPI_SwapByte(uint8_t Byte)
{
    uint8_t i, ByteReceive = 0U;
    uint8_t Mask, BitValue;

    for(i = 0U; i < 8U; i++)
    {
        Mask = (uint8_t)(0x80U >> i);
        BitValue = (Byte & Mask) != 0U;
        MySPI_W_MOSI(BitValue);
        MySPI_W_SCK(1U);
        if(MySPI_R_MISO()) {ByteReceive |= (0x80U >> i);}
        MySPI_W_SCK(0U);
    }

    return ByteReceive;
}

