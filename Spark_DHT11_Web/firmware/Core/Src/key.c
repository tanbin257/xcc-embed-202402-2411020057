/**
  ******************************************************************************
  * @file    bsp_keys.c
  * @brief   三个独立按键的 1 ms 采样消抖。
  *
  * 硬件：PE0 / PE1 / PE2，按键另一端接地，GPIO 配为内部上拉输入 -> 低有效。
  * 策略：连续 20 ms 采样一致才认定状态翻转；只对"按下"沿产生事件，
  *       主循环通过 Key_TakePress() 取走事件并执行相应动作。
  ******************************************************************************
  */
#include "key.h"
#include "app_config.h"

#define KEY_DEBOUNCE_MS   20u

typedef struct {
    uint8_t  stable;      /* 已确认的电平：1=松开，0=按下 */
    uint8_t  counter;     /* 连续相同采样的毫秒数 */
    uint8_t  event;       /* 待处理的按下事件 */
} key_state_t;

static key_state_t keys[KEY_COUNT];

static const uint16_t key_pins[KEY_COUNT] = {
    KEY_HOUR_PIN, KEY_MIN_PIN, KEY_SEC_PIN
};

void Key_Init(void)
{
    uint8_t i;
    for (i = 0; i < KEY_COUNT; i++) {
        keys[i].stable  = 1u;
        keys[i].counter = 0u;
        keys[i].event   = 0u;
    }
}

void Key_Scan1ms(void)
{
    uint8_t i;

    for (i = 0; i < KEY_COUNT; i++) {
        uint8_t level = (HAL_GPIO_ReadPin(KEY_PORT, key_pins[i]) == GPIO_PIN_SET) ? 1u : 0u;

        if (level == keys[i].stable) {
            keys[i].counter = 0u;
            continue;
        }

        if (++keys[i].counter >= KEY_DEBOUNCE_MS) {
            keys[i].counter = 0u;
            keys[i].stable  = level;
            if (level == 0u) {          /* 松开 -> 按下：产生一次事件 */
                keys[i].event = 1u;
            }
        }
    }
}

uint8_t Key_TakePress(uint8_t idx)
{
    if (idx >= KEY_COUNT) {
        return 0u;
    }
    if (keys[idx].event != 0u) {
        keys[idx].event = 0u;
        return 1u;
    }
    return 0u;
}
