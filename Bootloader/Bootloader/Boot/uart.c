#include "uart.h"
#include <string.h>

static BootUart_t BootUart;

/**
 * @brief  初始化串口
 * @param  Uart: 串口句柄
 * @retval HAL_StatusTypeDef
 */
HAL_StatusTypeDef BootUart_Init(UART_HandleTypeDef *Uart)
{
    HAL_StatusTypeDef State;

    /* 检查UART句柄和DMA接收通道是否有效 */
    if(!Uart || !Uart->hdmarx)
    {
        return HAL_ERROR;
    }

    /* 检查UART是否已就绪 */
    if(Uart->RxState != HAL_UART_STATE_READY)
    {
        return HAL_BUSY;
    }

    /* 保存UART句柄 */
    BootUart.Uart = Uart;
    /* 清零DMA读取位置 */
    BootUart.DmaReadPos = 0U;
    /* 清零环形缓冲区读取位置 */
    BootUart.RingReadPos = 0U;
    /* 清零环形缓冲区写入位置 */
    BootUart.RingWritePos = 0U;
    /* 清零接收错误标志 */
    BootUart.RxError = 0U;

    /* 启动DMA空闲中断接收 */
    State = HAL_UARTEx_ReceiveToIdle_DMA(Uart, BootUart.DmaBuffer, BOOT_UART_DMA_SIZE);

    /* 检查DMA接收是否成功 */
    if(State != HAL_OK)
    {
        BootUart.RxError = 1U;
    }

    return State;
}

void BootUart_OnRxEvent(UART_HandleTypeDef *Uart)
{
    uint16_t DmaWritePos;
    uint16_t DmaReadPos;
    uint16_t RingWritePos;
    uint16_t NextWritePos;

	/* 仅处理当前绑定串口的事件；若接收已出错，则停止搬运数据。 */
	if(Uart != BootUart.Uart || BootUart.RxError != 0U)
    {
        return ;
    }

    /* DMA 计数器记录剩余传输数。用缓冲区长度减去剩余数，得到 DMA 的当前写位置。 */
    DmaWritePos = (uint16_t)(BOOT_UART_DMA_SIZE - __HAL_DMA_GET_COUNTER(Uart->hdmarx));

    /* 写位置等于数组长度时，表示刚好到达末尾，将其换算为回绕后的下标 0。 */
    if(DmaWritePos == BOOT_UART_DMA_SIZE)
    {
        DmaWritePos = 0U;
    }

    DmaReadPos = BootUart.DmaReadPos;
    RingWritePos = BootUart.RingWritePos; 

    /* 从上次搬运结束的位置继续，直到追上本次记录的 DMA 写位置。 */
    while(DmaReadPos != DmaWritePos)
    {
        /* 先算出写入一个字节后的队列位置，用它判断队列是否还有空间。 */
        NextWritePos = (RingWritePos + 1U);

        /* 环形队列的最后一个槽位之后是下标 0。 */
        if(NextWritePos == BOOT_UART_RING_SIZE)
        {
            NextWritePos = 0U;
        }

        /* 队列预留一个空槽来区分空和满。下一写位置追上读位置，说明队列已满。 */
        if(NextWritePos == BootUart.RingReadPos)
        {
            BootUart.RxError = 1U;
            return ;
        }

        /* 将一个字节从 DMA 缓冲区搬入软件队列，再推进两边的位置。 */
        BootUart.RingBuffer[RingWritePos] = BootUart.DmaBuffer[DmaReadPos];
        DmaReadPos++;
        RingWritePos = NextWritePos;

        /* DMA 读位置到达末尾后，从缓冲区开头继续搬运。 */
        if(DmaReadPos == BOOT_UART_DMA_SIZE)
        {
            DmaReadPos = 0U;
        }
    }

    /* 保存搬运进度，下次接收事件从这里继续。 */
    BootUart.DmaReadPos = DmaReadPos;

    __DMB();
    /* 前面的内存屏障保证先写好队列数据，再更新共享写位置，读取方才能看到这批新数据。 */
    BootUart.RingWritePos = RingWritePos;
}

uint16_t BootUart_Read(uint8_t *Data, uint16_t Capacity)
{
	uint16_t ReadPos;
	uint16_t WritePos;
	uint16_t Available;
	uint16_t FirstLength;
	
	/* 目标指针为空、容量为零或接收已出错时，返回 0 字节。 */
	if(Data == NULL || Capacity == 0U || BootUart.RxError != 0U)
	{
		return 0U;
	}
	
	/* 记录本次读取使用的读写位置；内存屏障保证后续读取队列数据在取得写位置之后进行。 */
	ReadPos = BootUart.RingReadPos;
	WritePos = BootUart.RingWritePos;
	__DMB();
	
	/* 写位置大于等于读位置时，两者之差就是未读字节数；相等表示队列为空。 */
	if(WritePos >= ReadPos)
	{
		Available = WritePos - ReadPos;
	}
	else
	{
		/* 写位置已回绕时，未读数据分布在数组尾部和头部，两段长度相加。 */
		Available = BOOT_UART_RING_SIZE - ReadPos + WritePos;
	}
	
	/* 本次读取量不能超过调用方提供的目标缓冲区容量。 */
	if(Available > Capacity)
	{
		Available = Capacity;
	}
	
	/* 从读位置到数组末尾最多可连续复制这么多字节。 */
	FirstLength = BOOT_UART_RING_SIZE - ReadPos;
	
	/* 如果本次要读的数据更少，第一段只复制实际需要的长度。 */
	if(FirstLength > Available)
	{
		FirstLength = Available;
	}
	
	/* 先复制从当前读位置开始的连续数据。 */
	memcpy(Data, &BootUart.RingBuffer[ReadPos], FirstLength);
	
	/* 若第一段未复制完，则从数组开头复制剩余数据，接到目标缓冲区第一段之后。 */
	if(Available > FirstLength)
	{
		memcpy(&Data[FirstLength], BootUart.RingBuffer, Available - FirstLength);
	}
	
	/* 按实际读取量推进读位置；到达或越过队列末尾时，将下标折回数组范围。 */
	ReadPos += Available;
	
	if(ReadPos >= BOOT_UART_RING_SIZE)
	{
		ReadPos -= BOOT_UART_RING_SIZE;
	}
	
	__DMB();
	/* 先完成数据复制，再更新共享读位置，接收方随后可以复用这些槽位。 */
	BootUart.RingReadPos = ReadPos;
	
	/* 返回实际复制到 Data 中的字节数。 */
	return Available;
}

/* 有错误函数，将接收错误标志制1 */
void BootUart_OnError(UART_HandleTypeDef *Uart)
{
	if(Uart == BootUart.Uart)
	{
		BootUart.RxError = 1U;
	}
}

uint8_t BootUart_HasError(void)
{
	return BootUart.RxError;
}


