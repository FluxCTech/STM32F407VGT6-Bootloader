#ifndef BOOT_UART_H
#define BOOT_UART_H

#include "main.h"

class Class_BootUart
{
	
public:
	HAL_StatusTypeDef Init(UART_HandleTypeDef *uart);
    uint16_t Read(uint8_t *data, uint16_t capacity);
    uint32_t GetTxDropCount() const { return TxDropCount; }
    bool CanSend() const { return !HasError() && TxCount < TxDepth; }
    uint8_t HasError() const { return RxError || TxFault; }

    // 由文件末尾的 HAL 回调调用
    void OnRxEvent(UART_HandleTypeDef *uart);
    void OnError(UART_HandleTypeDef *uart);

	/* 数据发送入队 */
	bool Send(const uint8_t *data,
			  uint16_t len);

	/* DMA发送任务处理 */
	void ProcessTx();

	/* DMA发送完成事件 */
	void OnTxComplete(
		UART_HandleTypeDef *uart
	);

private:

    /* 缓冲区容量配置 */
    static const uint16_t DmaSize = 256U;
    static const uint16_t RingSize = 1024U;

	/* 发送缓冲区配置 */
	static const uint16_t TxSize = 16U;
	static const uint16_t TxDepth = 20U;

	/* 单个发送数据帧 */
	struct TxSlot
	{
		uint8_t Data[TxSize];
		uint16_t Length;
	};

	/* 发送环形队列 */
	TxSlot Tx[TxDepth];

	/* 发送队列读写位置 */
	uint16_t TxRead;
	uint16_t TxWrite;

	/* 当前队列中的数据帧数量 */
	uint16_t TxCount;

    /* 主循环中发送入队失败的累计次数 */
    uint32_t TxDropCount;

	/* DMA发送忙标志 */
	bool TxBusy;

	/* 发送启动错误标志 */
	bool TxFault;

	/* DMA发送完成标志 */
	volatile bool TxDone;

	/* 串口句柄 */
	UART_HandleTypeDef *Port;

    /* DMA接收缓冲区 */
    uint8_t Dma[DmaSize];
    uint16_t DmaRead;

    /* 环形缓冲区 */
    uint8_t Ring[RingSize];
    volatile uint16_t ReadPos;
    volatile uint16_t WritePos;

	/* 错误标志 */
    volatile uint8_t RxError;
	
};

extern Class_BootUart BootUart;

#endif
