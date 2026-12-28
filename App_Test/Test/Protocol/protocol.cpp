#include "protocol.h"
#include "crc.h"

Class_Protocol Protocol;

/**
 * @brief 判断当前数据帧CRC是否正确
 *
 * @return true  校验成功
 * @return false 校验失败
 */
bool Class_Protocol::CheckCRC() const
{
    /* 防止数据长度越界 */

    if(Temp.Length > sizeof(Temp.Data))
    {
        return false;
    }

    /* CRC计算缓冲区 */

    uint8_t buf[4 + sizeof(Temp.Data)];

    /* 帧头 */

    buf[0] = 0xAA;

    /* 数据长度 */

    buf[1] = (uint8_t)(Temp.Length >> 8);

    buf[2] = (uint8_t)Temp.Length;

    /* 命令 */

    buf[3] = Temp.Cmd;

    /* 参数数据 */

    for(uint16_t i = 0; i < Temp.Length; ++i)
    {
        buf[4 + i] = Temp.Data[i];
    }

    /* 调用通用CRC算法 */

    uint16_t CalcCRC =
        Class_CRC::Modbus_CRC16(
            buf,
            4U + Temp.Length
        );

    /* 比较校验结果 */

    return RxCRC == CalcCRC;
}

/**
 * @brief 逐字节解析通信数据
 *
 * @param b   当前接收字节
 * @param now 当前系统时间
 * @param out 输出完整数据帧
 *
 * @return true  收到完整有效数据帧
 * @return false 等待后续数据或数据错误
 */
bool Class_Protocol::Parse(uint8_t b,
                           uint32_t now,
                           ProtocolFrame &out)
{
    /* 接收超时处理 */

    if(State != Head && now - LastTick >= 200U)
    {
        State = Head;
    }

    LastTick = now;

    switch(State)
    {
        /* 等待帧头 */

        case Head:
        {
            if(b == 0xAA)
            {
                State = LenH;
            }

            break;
        }

        /* 接收数据长度高8位 */

        case LenH:
        {
            if(b == 0xAA)
            {
                break;
            }

            Temp.Length = b << 8;

            State = LenL;

            break;
        }

        /* 接收数据长度低8位 */

        case LenL:
        {
            Temp.Length |= b;

            if(Temp.Length == 0 ||
               Temp.Length == 4)
            {
                State = Command;
            }
            else
            {
                State = (b == 0xAA) ? LenH : Head;
            }

            break;
        }

        /* 接收命令 */

        case Command:
        {
            Temp.Cmd = b;

            Index = 0;

            /* 带4字节参数的命令 */

            if(Temp.Length == 4 &&
               b == Cmd_LED_BLINK)
            {
                State = Payload;
            }

            /* 不带参数的命令 */

            else if(Temp.Length == 0 &&
                    (b == Cmd_LED_ON ||
                     b == Cmd_LED_OFF ||
                     b == Cmd_LED_TOGGLE))
            {
                State = CRCH;
            }

            /* 非法命令或长度 */

            else
            {
                State = (b == 0xAA) ? LenH : Head;
            }

            break;
        }

        /* 接收参数 */

        case Payload:
        {
            Temp.Data[Index++] = b;

            if(Index == Temp.Length)
            {
                State = CRCH;
            }

            break;
        }

        /* 接收CRC高8位 */

        case CRCH:
        {
            RxCRC = b << 8;

            State = CRCL;

            break;
        }

        /* 接收CRC低8位 */

        case CRCL:
        {
            RxCRC |= b;

            State = Tail;

            break;
        }

        /* 接收帧尾 */

        case Tail:
        {
            State = (b == 0xAA) ? LenH : Head;

            /* 判断帧尾 */

            if(b != 0xCF)
            {
                return false;
            }

            /* 判断CRC */

            if(!CheckCRC())
            {
                return false;
            }

            /* 输出完整数据帧 */

            out = Temp;

            return true;
        }
    }

    return false;
}

/**
 * @brief 通信协议发送函数
 *
 * @param cmd  命令
 * @param data 参数地址
 * @param len  参数长度
 * @param tx   底层发送函数
 *
 * @return true  发送成功
 * @return false 发送失败
 */
bool Class_Protocol::Send(
    uint8_t cmd,
    const uint8_t *data,
    uint16_t len,
    SendFunc tx) const
{
    /* 检查发送参数 */

    if(!tx ||
       len > sizeof(Temp.Data) ||
       (len && !data))
    {
        return false;
    }

    /* 定义发送缓冲区 */

    uint8_t buf[7 + sizeof(Temp.Data)];

    /* 帧头 */

    buf[0] = 0xAA;

    /* 参数长度 */

    buf[1] = (uint8_t)(len >> 8);

    buf[2] = (uint8_t)len;

    /* 命令 */

    buf[3] = cmd;

    /* 参数数据 */

    for(uint16_t i = 0; i < len; ++i)
    {
        buf[4 + i] = data[i];
    }

    /* 参与CRC计算的数据长度 */

    uint16_t n = 4U + len;

    /* 计算CRC16 */

    uint16_t crc =
        Class_CRC::Modbus_CRC16(buf, n);

    /* CRC高8位 */

    buf[n++] = (uint8_t)(crc >> 8);

    /* CRC低8位 */

    buf[n++] = (uint8_t)crc;

    /* 帧尾 */

    buf[n++] = 0xCF;

    /* 调用底层发送函数 */

    return tx(buf, n);
}

