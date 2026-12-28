#ifndef __M_SPI_H
#define __M_SPI_H

#include <stdint.h>

/* 设置空闲电平：片选为高，时钟为低。 */
void MySPI_Init(void);
/* 拉低片选，开始一次 SPI 事务。 */
void MySPI_Start(void);
/* 拉高片选，结束当前事务。 */
void MySPI_Stop(void);
/* 高位先行，同时发送和接收一个字节，返回从设备输出的数据。 */
uint8_t MySPI_SwapByte(uint8_t Byte);

#endif


