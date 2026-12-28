#ifndef __BOOT_UART_H
#define __BOOT_UART_H

#include "main.h"

/* DMA 接收区有 256 个字节，合法下标为 0～255。 */
#define BOOT_UART_DMA_SIZE			256U
/* 软件队列有 1024 个槽位；为区分空和满，最多存 1023 个未读字节。 */
#define BOOT_UART_RING_SIZE			1024U

typedef struct
{
	UART_HandleTypeDef *Uart;   /* 当前接收数据所用的串口句柄 */  /* 当前接收数据所用的串口句柄 */
	
    uint8_t DmaBuffer[BOOT_UART_DMA_SIZE];  /* DMA 将串口收到的字节写入此缓冲区 */  /* DMA 将串口收到的字节写入此缓冲区 */
    uint16_t DmaReadPos;  /* 下一个待搬入软件队列的 DMA 缓冲区下标 */  /* 下一个待搬入软件队列的 DMA 缓冲区下标 */


    uint8_t RingBuffer[BOOT_UART_RING_SIZE];  /* 软件环形队列，保存尚未被应用程序读取的字节 */  /* 软件环形队列，保存尚未被应用程序读取的字节 */
    volatile uint16_t RingReadPos;  /* 应用程序下一次从队列读取的位置 */
    volatile uint16_t RingWritePos;  /* 接收事件处理函数下一次向队列写入的位置 */

    volatile uint8_t RxError;  /* 接收错误标志：0 表示正常，1 表示已出错 */
   
}BootUart_t;

/* 初始化接收状态并启动串口 DMA 接收，返回 HAL 状态码。 */
HAL_StatusTypeDef BootUart_Init(UART_HandleTypeDef *Uart);
/* 从环形队列读取最多 Capacity 字节到 Data，返回实际读取的字节数。 */
uint16_t BootUart_Read(uint8_t *Data, uint16_t Capacity);

/* 处理串口错误通知；如果是当前使用的串口，就置位接收错误标志。 */
void BootUart_OnError(UART_HandleTypeDef *Uart);
/* 处理串口接收事件，将 DMA 缓冲区中的新增数据搬入环形队列。 */
void BootUart_OnRxEvent(UART_HandleTypeDef *Uart);

/* 从环形队列读取最多 Capacity 字节到 Data，返回实际读取的字节数。 */
uint16_t BootUart_Read(uint8_t *Data, uint16_t Capacity);
/* 查询接收错误标志：返回 0 表示正常，返回 1 表示已出错。 */
uint8_t BootUart_HasError(void);

#endif
