/**
  ******************************************************************************
  * @file    dht11.c
  * @brief   DHT11 单总线读取实现。
  *
  * 时序（一次完整读取约 20~25 ms）：
  *   1) 主机把总线拉低 20 ms（≥18 ms），随后释放为输入上拉；
  *   2) DHT11 回应 80 us 低 + 80 us 高；
  *   3) 之后 40 bit，每 bit = 50 us 低 + 高电平（26~28 us 为 0，70 us 为 1）；
  *   4) 5 字节：湿度整数、湿度小数、温度整数、温度小数、校验和（前四字节之和低 8 位）。
  *
  * 微秒时基用内核 DWT 周期计数器（168 MHz），不依赖空循环；
  * 每一段电平等待都有上限，避免总线异常时把主循环卡死。
  ******************************************************************************
  */
#include "dht11.h"
#include "app_config.h"

#define CYCLES_PER_US   (SystemCoreClock / 1000000u)
#define WAIT_MAX_US     DHT_TIMEOUT_US
#define BIT_THRESHOLD_US 50u        /* >50 us 的高电平判为 1 */

static void dht_pin_output(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin   = DHT_PIN;
    gpio.Mode  = GPIO_MODE_OUTPUT_PP;
    gpio.Pull  = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT_PORT, &gpio);
}

static void dht_pin_input(void)
{
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin   = DHT_PIN;
    gpio.Mode  = GPIO_MODE_INPUT;
    gpio.Pull  = GPIO_PULLUP;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DHT_PORT, &gpio);
}

static uint8_t dht_level(void)
{
    return (HAL_GPIO_ReadPin(DHT_PORT, DHT_PIN) == GPIO_PIN_SET) ? 1u : 0u;
}

/* 等待总线变为 level，超过 timeout_us 返回 0 */
static uint8_t wait_level(uint8_t level, uint16_t timeout_us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t limit = (uint32_t)timeout_us * CYCLES_PER_US;

    while (dht_level() != level) {
        if ((uint32_t)(DWT->CYCCNT - start) > limit) {
            return 0u;
        }
    }
    return 1u;
}

/* 测量当前高电平持续时间（us），超时返回 0 */
static uint16_t measure_high(uint16_t timeout_us)
{
    uint32_t start = DWT->CYCCNT;
    uint32_t limit = (uint32_t)timeout_us * CYCLES_PER_US;

    while (dht_level() != 0u) {
        if ((uint32_t)(DWT->CYCCNT - start) > limit) {
            return 0u;
        }
    }
    return (uint16_t)((uint32_t)(DWT->CYCCNT - start) / CYCLES_PER_US);
}

void Dht_Init(void)
{
    /* 使能 DWT 周期计数器 */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
    DWT->CYCCNT = 0u;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;

    dht_pin_input();            /* 空闲时释放总线（上拉为高） */
}

uint8_t Dht_Read(dht_sample_t *out)
{
    uint8_t  buf[5] = { 0, 0, 0, 0, 0 };
    uint8_t  i, j;
    uint16_t high_us;
    uint8_t  sum;

    /* 1) 起始信号：拉低 20 ms —— 期间 TIM7/USART 中断照常运行 */
    dht_pin_output();
    HAL_GPIO_WritePin(DHT_PORT, DHT_PIN, GPIO_PIN_RESET);
    HAL_Delay(DHT_START_LOW_MS);
    dht_pin_input();

    /* 2) 等待 DHT11 响应：先低 80 us，再高 80 us */
    if (!wait_level(0u, WAIT_MAX_US)) {
        return DHT_ERR_TIMEOUT;             /* 传感器没响应 */
    }
    if (!wait_level(1u, WAIT_MAX_US)) {
        return DHT_ERR_TIMEOUT;
    }
    if (!wait_level(0u, WAIT_MAX_US)) {
        return DHT_ERR_TIMEOUT;
    }

    /* 3) 读 40 bit：每位先 50 us 低，随后高电平的长短决定 0/1 */
    for (i = 0u; i < 5u; i++) {
        for (j = 0u; j < 8u; j++) {
            if (!wait_level(1u, WAIT_MAX_US)) {
                return DHT_ERR_TIMEOUT;
            }
            high_us = measure_high(WAIT_MAX_US);
            if (high_us == 0u) {
                return DHT_ERR_PULSE;       /* 高电平超时：位宽异常 */
            }
            buf[i] = (uint8_t)(buf[i] << 1);
            if (high_us > BIT_THRESHOLD_US) {
                buf[i] |= 1u;
            }
            if (!wait_level(0u, WAIT_MAX_US)) {
                return DHT_ERR_TIMEOUT;
            }
        }
    }

    /* 4) 校验：前 4 字节之和的低 8 位应等于第 5 字节 */
    sum = (uint8_t)(buf[0] + buf[1] + buf[2] + buf[3]);
    if (sum != buf[4]) {
        return DHT_ERR_CHECK;
    }

    if (out != 0) {
        out->humi_int = buf[0];
        out->humi_dec = buf[1];
        out->temp_int = buf[2];
        out->temp_dec = buf[3];
    }
    return DHT_OK;
}
