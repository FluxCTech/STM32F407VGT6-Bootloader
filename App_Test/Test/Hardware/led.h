#ifndef LED_H
#define LED_H

#include "main.h"

enum Enum_LED_Status
{
    LED_Status_DISABLE = 0,
    LED_Status_ENABLE
};

class Class_LED
{
public:
    void Init(GPIO_TypeDef *Port, uint16_t Pin,
              GPIO_PinState Active_Level = GPIO_PIN_SET);

    /* 手动控制会停止闪烁 */
    void Toggle(void);
    void Set_Status(Enum_LED_Status Status);
    Enum_LED_Status Get_Status(void) const;

    /* 亮灭时长单位为毫秒。主循环持续调用 Update。 */
    bool Blink(uint16_t onMs, uint16_t offMs);
    void Update(void);
    bool IsBlinking(void) const { return Blinking; }

private:
    void Write(Enum_LED_Status Status);
    GPIO_TypeDef *GPIO_Port;
    uint16_t GPIO_Pin;
    GPIO_PinState GPIO_Active_Level;

    bool Blinking;
    uint16_t OnMs;
    uint16_t OffMs;
    uint32_t ChangedAt;
};

extern Class_LED BSP_LED;

#endif
