/**
  ******************************************************************************
  * @file    app.h
  * @brief   应用层接口：串口文本协议（ENV/ERR/ACK/TIME）+ 采集调度 + LCD 界面。
  *
  * 上行报文（每条以换行结束，串口助手可直接看文本）：
  *   Hello World              上电一行，上位机据此识别复位、清除旧校时提示
  *   ENV,<序号>,<温度>,<湿度>,OK    例：ENV,12,26.5,53.0,OK
  *   ERR,DHT11,<错误码>            例：ERR,DHT11,3（保留上次有效读数）
  *   ACK,<计数>                    每处理一个下行字节回一条，计数 0..255 回绕
  *   TIME,OK / TIME,INVALID        一个完整 7 字节日期包的处理结果
  *
  * 下行报文：7 个原始字节 = 年(2000+)、月、日、星期(1~7)、时、分、秒。
  *           0xFF 在每个字段都非法，因此 7 个 0xFF 一定被整组拒绝（用于探测边界）。
  ******************************************************************************
  */
#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

typedef struct {
    uint8_t  valid;        /* 是否已有有效样本 */
    uint8_t  status;       /* 0=OK，非 0=最近一次错误码 */
    uint8_t  humi_int;
    uint8_t  humi_dec;
    uint8_t  temp_int;
    uint8_t  temp_dec;
    uint8_t  env_seq;      /* 最近一条 ENV 的序号 */
    uint16_t env_count;    /* 成功样本数 */
    uint16_t err_count;    /* 采集失败次数 */
    uint8_t  last_err;     /* 最近一次错误码 */
    uint8_t  ack_count;    /* 最近一次 ACK 的计数值 */
    uint8_t  rx_count;     /* 累计收到的下行字节 */
    uint16_t pkt_ok;       /* 合法日期包数 */
    uint16_t pkt_bad;      /* 被拒日期包数 */
} app_state_t;

void                App_Init(void);          /* 上电：Hello World + 界面首帧 */
void                App_OnSecondTick(void);  /* TIM6（1 Hz）中断里调用 */
void                App_Task(void);          /* 主循环：收包 / 采集 / 刷新界面 */
void                App_RxByte(uint8_t b);   /* USART1 中断里调用：入队 */
const app_state_t  *App_State(void);
uint8_t             App_QueueCount(void);    /* 队列里待处理字节数 */
uint8_t             App_PopByte(void);       /* 取 1 字节（调用者关中断） */

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
