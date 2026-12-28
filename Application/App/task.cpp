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

/* ֻ����������У��ͨ����������ʧ�ܴ����ɴ���������¼�� */
static void ProtocolTask(void)
{
    uint8_t data[128];
    const uint16_t length = BootUart.Read(data, sizeof(data));
    ProtocolFrame frame;

    for (uint16_t i = 0; i < length; ++i)
    {
        if (!Protocol.Parse(data[i], HAL_GetTick(), frame)) continue;

        const bool ok = ExecuteFrame(frame);
        uint8_t ack[2];
        ack[0] = frame.Cmd;
        ack[1] = ok ? 0x00 : 0x01;
        Protocol.Send(Cmd_ACK, ack, sizeof(ack), UartSend);
    }
}

void Task_Loop(void)
{
    BootUart.ProcessTx();
    ProtocolTask();
    BSP_LED.Update();
}

/* ���ڻص� */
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
