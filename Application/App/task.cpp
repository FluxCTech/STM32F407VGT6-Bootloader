#include "task.h"
#include "led.h"
#include "usart.h"
#include "boot_uart.h"
#include "protocol.h"

void Task_Init(void)
{
    BSP_LED.Init(LED_GPIO_Port, LED_Pin);
    
    if (BootUart.Init(&huart1) != HAL_OK)
        Error_Handler();
}

static bool ExecuteFrame(const ProtocolFrame &f)
{
    switch (f.Cmd)
    {
        case Cmd_LED_ON:
            BSP_LED.Set_Status(LED_Status_ENABLE);
            return true;

        case Cmd_LED_OFF:
            BSP_LED.Set_Status(LED_Status_DISABLE);
            return true;

        case Cmd_LED_TOGGLE:
            BSP_LED.Toggle();
            return true;

        case Cmd_LED_BLINK:
        {
            if (f.Length != 4U) return false;
            const uint16_t on = (f.Data[0] << 8) | f.Data[1];
            const uint16_t off = (f.Data[2] << 8) | f.Data[3];
            return BSP_LED.Blink(on, off);
        }

        default:
            return false;
    }
}

static bool UartSend(uint8_t *buf, uint16_t len)
{
    return BootUart.Send(buf, len);
}

/* 应答队列满时暂停解析，后续命令留在接收环形缓冲区。 */
static void ProtocolTask(void)
{
    ProtocolFrame frame;
    uint8_t byte;
    for (uint16_t i = 0; i < 128U && BootUart.CanSend(); ++i)
    {
        if (!BootUart.Read(&byte, 1U)) break;
        if (!Protocol.Parse(byte, HAL_GetTick(), frame)) continue;

        const bool ok = ExecuteFrame(frame);
        uint8_t ack[2];
        ack[0] = frame.Cmd;
        ack[1] = ok ? 0x00 : 0x01;
        Protocol.Send(Cmd_ACK, ack, sizeof(ack), UartSend);
    }
}

void Task_Loop(void)
{
    if (BootUart.HasError())
    {
        // 在主循环恢复 DMA，丢弃出错时残留的半帧和未完成的应答。
        if (HAL_UART_Abort(&huart1) == HAL_OK)
        {
            Protocol = Class_Protocol();
            BootUart.Init(&huart1);
        }
    }
    else
    {
        BootUart.ProcessTx();
        ProtocolTask();
    }
    BSP_LED.Update();
}

/* 串口回调 */
void HAL_UARTEx_RxEventCallback(UART_HandleTypeDef *Uart, uint16_t Size)
{
    (void)Size;
    BootUart.OnRxEvent(Uart);
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *Uart)
{
    BootUart.OnTxComplete(Uart);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *Uart)
{
    BootUart.OnError(Uart);
}
