/**
  ******************************************************************************
  * @file    dht11.h
  * @brief   DHT11 单总线读取（PC13）。轮询式时序 + DWT 微秒时基 + 分级错误码。
  *
  * 返回码与 ERR 报文的第三字段对应：
  *   0 = 成功      1 = 无响应/超时    2 = 位宽异常（脉宽超限）   3 = 校验和错误
  ******************************************************************************
  */
#ifndef DHT11_H
#define DHT11_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define DHT_OK          0u
#define DHT_ERR_TIMEOUT 1u
#define DHT_ERR_PULSE   2u
#define DHT_ERR_CHECK   3u

typedef struct {
    uint8_t humi_int;   /* %RH 整数   */
    uint8_t humi_dec;   /* %RH 小数   */
    uint8_t temp_int;   /* ℃ 整数    */
    uint8_t temp_dec;   /* ℃ 小数    */
} dht_sample_t;

void    Dht_Init(void);                     /* 释放总线 + 使能 DWT 计数器 */
uint8_t Dht_Read(dht_sample_t *out);        /* 阻塞约 20~25 ms，返回码见上 */

#ifdef __cplusplus
}
#endif

#endif /* DHT11_H */
