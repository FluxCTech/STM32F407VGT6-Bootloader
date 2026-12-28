#include "led.h"

Class_LED BSP_LED;

void Class_LED::Init(GPIO_TypeDef *Port, uint16_t Pin, GPIO_PinState Active_Level)
{
    GPIO_Port = Port;
    GPIO_Pin = Pin;
    GPIO_Active_Level = Active_Level;
    OnMs = OffMs = 0U;
    ChangedAt = 0U;
    Set_Status(LED_Status_DISABLE);
}

/* 只操作引脚，不改变闪烁模式。 */
void Class_LED::Write(Enum_LED_Status Status)
{
    GPIO_PinState level = GPIO_Active_Level;
    if (Status == LED_Status_DISABLE)
        level = (level == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET;
    HAL_GPIO_WritePin(GPIO_Port, GPIO_Pin, level);
}

void Class_LED::Set_Status(Enum_LED_Status Status)
{
    Blinking = false;
    Write(Status);
}

Enum_LED_Status Class_LED::Get_Status(void) const
{
    GPIO_PinState level = (GPIO_Port->ODR & GPIO_Pin) ? GPIO_PIN_SET : GPIO_PIN_RESET;
    return (level == GPIO_Active_Level) ? LED_Status_ENABLE : LED_Status_DISABLE;
}

void Class_LED::Toggle(void)
{
    Blinking = false;
    HAL_GPIO_TogglePin(GPIO_Port, GPIO_Pin);
}

bool Class_LED::Blink(uint16_t onMs, uint16_t offMs)
{
    /* 参数无效时保持原来的状态和计时。 */
    if (!onMs || !offMs) return false;

    OnMs = onMs;
    OffMs = offMs;
    Blinking = true;
    Write(LED_Status_ENABLE);
    ChangedAt = HAL_GetTick();
    return true;
}

void Class_LED::Update(void)
{
    if (!Blinking) return;

    const uint32_t now = HAL_GetTick();
    const uint16_t duration = (Get_Status() == LED_Status_ENABLE) ? OnMs : OffMs;
    if (now - ChangedAt >= duration)
    {
        HAL_GPIO_TogglePin(GPIO_Port, GPIO_Pin);
        ChangedAt = now;
    }
}
