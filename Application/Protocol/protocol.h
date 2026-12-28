#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>

/* 命令类型 */
enum Enum_Protocol_Cmd
{
	Cmd_LED_ON 		= 0x01,
	Cmd_LED_OFF		= 0x02,
	Cmd_LED_TOGGLE  = 0x03,
	Cmd_LED_BLINK   = 0x04,
	
	Cmd_ACK 		= 0x80,
};

/* 通信数据帧 */
struct ProtocolFrame
{
	uint8_t Cmd;
	
	uint16_t Length;
	
	uint8_t Data[4];
};

class Class_Protocol
{
public:

	/* 发送函数指针类型 */
	typedef bool (*SendFunc)(uint8_t *Data, uint16_t Length);

    /* 构造函数 */
    Class_Protocol()
        : State(Head), Index(0), LastTick(0),Temp(), RxCRC(0)
    {
    }

    /* 协议解析函数 */
    bool Parse(uint8_t b,
               uint32_t now,
               ProtocolFrame &out);	
			
    /* 协议发送 */

    bool Send(uint8_t cmd,
              const uint8_t *data,
              uint16_t len,
              SendFunc tx) const;
			  
private:	
		/* 接收状态 */
	enum RxState
	{
		Head,				// 帧头
		LenH,				// 数据长度高八位
		LenL,				// 数据长度低八位
		Command,			// 命令类型
		Payload,			// 详细命令
		CRCH,				// CRC帧头
		CRCL,				// CRC帧尾
		Tail				// 帧尾
	};
	
	/* 当前接收状态 */
	RxState State;

	/* 参数接收下标 */
	uint16_t Index;
		
    /* 上一次处理字节的时间 */
    uint32_t LastTick;

    /* 临时接收帧 */
    ProtocolFrame Temp;	
	
    /* 接收到的CRC校验值 */
    uint16_t RxCRC;
	
    /* 协议CRC校验函数 */
    bool CheckCRC() const;
	
};

extern Class_Protocol Protocol;

#endif
