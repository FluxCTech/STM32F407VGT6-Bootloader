#ifndef __XMODEM_CRC_H
#define __XMODEM_CRC_H

#include "main.h"

/* 128 字节数据包的起始符，STX 表示本工程不支持的长包。 */
#define XM_SOH              0x01U
#define XM_STX              0x02U
/* 传输结束符。ACK 表示确认，NAK 请求重发，CAN 表示取消。 */
#define XM_EOT              0x04U
#define XM_ACK              0x06U
#define XM_NAK              0x15U
#define XM_CAN              0x18U
#define XM_CRC_REQUEST      0x43U       /* ASCII 'C' */

#define XM_DATA_SIZE        128U
/* 包头之后依次为包号、包号反码、128 字节数据和两字节 CRC。 */
#define XM_BODY_SIZE        132U        
/* 接收端使用的重试次数上限。 */
#define XM_MAX_RETRIES      20U         

/* 发送一个协议控制字节。 */
HAL_StatusTypeDef Boot_XmSend(uint8_t value);
/* 在总超时时间内读满 size 字节，出错或超时由返回值报告。 */
HAL_StatusTypeDef Boot_XmRead(uint8_t *dst, uint16_t size,
                                     uint32_t timeoutMs);
/* 计算 CRC-16/XMODEM，初值为 0，多项式为 0x1021。 */
uint16_t Boot_XmCrc16(const uint8_t *data, uint16_t length);

#endif
