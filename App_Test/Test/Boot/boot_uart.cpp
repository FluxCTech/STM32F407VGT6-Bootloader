#include "boot_uart.h"
#include <string.h>

// 静态存储期，启动时自动清零。HAL 回调只转发给这个实例。
Class_BootUart BootUart;

HAL_StatusTypeDef Class_BootUart::Init(UART_HandleTypeDef *uart)
{
    if (!uart || !uart->hdmarx || !uart->hdmatx) return HAL_ERROR;
    if (uart->RxState != HAL_UART_STATE_READY) return HAL_BUSY;

    Port = uart;
    DmaRead = 0;
    ReadPos = 0;
    WritePos = 0;
    RxError = 0;

    /* 上电初始化发送队列 */
    TxRead = TxWrite = TxCount = 0;
    TxDropCount = 0U;
    TxBusy = false;
    TxDone = false;
    TxFault = false;

    HAL_StatusTypeDef State = HAL_UARTEx_ReceiveToIdle_DMA(Port, Dma, DmaSize);
    if (State != HAL_OK) RxError = 1;
    return State;
}

void Class_BootUart::OnRxEvent(UART_HandleTypeDef *uart)
{
    if (!uart || uart != Port || RxError) return;

    // Dma 半满、全满、空闲事件统一读取当前写入位置。
    uint16_t end = static_cast<uint16_t>(DmaSize - __HAL_DMA_GET_COUNTER(uart->hdmarx));
    if (end == DmaSize) end = 0;
    uint16_t src = DmaRead;
    uint16_t dst = WritePos;
    const uint16_t rd = ReadPos;
    __DMB();

    // 计算待搬运量，保留一个空位来区分队满和队空。
    uint16_t count = end >= src ? end - src : DmaSize - src + end;
    const uint16_t used = dst >= rd ? dst - rd : RingSize - rd + dst;
    if (count > RingSize - 1U - used)
    {
        RxError = 1;
        return;
    }

    // 每次复制到源或目标数组的末尾，跨界后从零继续。
    while (count)
    {
        uint16_t n = count;
        if (n > DmaSize - src) n = DmaSize - src;
        if (n > RingSize - dst) n = RingSize - dst;
        memcpy(Ring + dst, Dma + src, n);
        src += n;
        dst += n;
        count -= n;
        if (src == DmaSize) src = 0;
        if (dst == RingSize) dst = 0;
    }
    DmaRead = end;
    __DMB(); // 数据全部复制完，再对主循环公布写位置
    WritePos = dst;
}

uint16_t Class_BootUart::Read(uint8_t *data, uint16_t capacity)
{
    if (!data || !capacity || RxError) return 0;

    uint16_t rd = ReadPos;
    const uint16_t wr = WritePos;
    __DMB();
    uint16_t n = wr >= rd ? wr - rd : RingSize - rd + wr;
    if (n > capacity) n = capacity;
    if (!n) return 0;

    uint16_t first = RingSize - rd;
    if (first > n) first = n;
    memcpy(data, Ring + rd, first);
    if (n > first) memcpy(data + first, Ring, n - first);

    rd += n;
    if (rd >= RingSize) rd -= RingSize;
    __DMB();
    ReadPos = rd;
    return n;
}

void Class_BootUart::OnError(UART_HandleTypeDef *uart)
{
    if (uart && uart == Port) RxError = 1;
}

/* 主循环入队。复制完整帧，避免 DMA 引用协议层的局部数组。 */
bool Class_BootUart::Send(const uint8_t *data, uint16_t len)
{
    if (!Port || !Port->hdmatx || RxError || TxFault ||
        !data || !len || len > TxSize || TxCount >= TxDepth)
    {
        ++TxDropCount;
        return false;
    }

    memcpy(Tx[TxWrite].Data, data, len);
    Tx[TxWrite].Length = len;
    TxWrite = (TxWrite + 1U) % TxDepth;
    ++TxCount;
    return true;
}

/* 中断只置标志，队列下标由主循环管理。 */
void Class_BootUart::OnTxComplete(UART_HandleTypeDef *uart)
{
    if (uart == Port) TxDone = true;
}

void Class_BootUart::ProcessTx()
{
    if (RxError || TxFault) return;

    /* 正在发送的帧仍占用队列位置，直到串口发送完成。 */
    if (TxBusy)
    {
        if (!TxDone) return;
        TxBusy = false;
        TxRead = (TxRead + 1U) % TxDepth;
        --TxCount;
    }

    if (!TxCount) return;

    TxDone = false;
    TxSlot &slot = Tx[TxRead];
    HAL_StatusTypeDef status =
        HAL_UART_Transmit_DMA(Port, slot.Data, slot.Length);

    /* HAL_BUSY 时保留队首，下一轮重试。 */
    if (status == HAL_OK) TxBusy = true;
    else if (status != HAL_BUSY) TxFault = true;
}
