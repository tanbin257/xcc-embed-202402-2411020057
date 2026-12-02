/**
  ******************************************************************************
  * @file    app.c
  * @brief   业务核心：串口文本协议、采集调度、LCD 界面与局部刷新。
  *
  * 职责划分（与课件“中断与主循环分工”一致）：
  *   USART1 中断  → 只入队（128 字节环形缓冲），立即续订接收
  *   TIM6  1 Hz   → 软件时钟走秒；每 2 s 置一次采集请求（上电先等 2 s）
  *   TIM7  1 kHz  → 数码管扫描一位 + 三个按键 20 ms 消抖
  *   主循环       → 取字节→ACK→组包→校验→TIME；执行 DHT11 采集；局部刷新 LCD
  *
  * 为什么要队列：中断只保存字节，组包/应答/写时钟放到主循环，避免在中断里做长事务；
  * 队列满时丢弃并计错，不把“丢弃”当成“处理成功”。
  ******************************************************************************
  */
#include "app.h"
#include "app_config.h"
#include "clock.h"
#include "dht11.h"
#include "key.h"
#include "lcd.h"
#include "seg.h"
#include "usart.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* ---------------- 环形队列 ---------------- */
#define RXQ_SIZE   128u
#define RXQ_MASK   (RXQ_SIZE - 1u)

static volatile uint8_t  s_q[RXQ_SIZE];
static volatile uint16_t s_head = 0u;
static volatile uint16_t s_tail = 0u;
static volatile uint16_t s_drop = 0u;

/* ---------------- 状态 ---------------- */
volatile uint32_t g_bc = 0u;      /* App_Init 进度面包屑（调试用） */
static app_state_t s_st;
static dht_sample_t s_sample;

static volatile uint8_t s_dht_req = 0u;      /* 主循环消费的采集请求 */
static uint8_t          s_uptime_s = 0u;     /* 上电秒数（限 255） */
static uint8_t          s_since_read = 0u;   /* 距上次采集的秒数 */
static uint8_t          s_has_read = 0u;

/* ---------------- 下行组包 ---------------- */
#define PKT_LEN    7u
static uint8_t s_pkt[PKT_LEN];
static uint8_t s_pos = 0u;

/* ---------------- 界面判脏缓存 ---------------- */
static uint32_t s_ui_seq = 0xFFFFFFFFu;
static char     s_ui_date[24];
static uint8_t  s_ui_sample[8];
static uint16_t s_ui_stat_key = 0xFFFFu;
static uint16_t s_ui_diag_key = 0xFFFFu;

/* ======================================================================= */
/* 发送工具                                                                 */
/* ======================================================================= */
static void send_line(const char *fmt, ...)
{
    char     buf[64];
    va_list  ap;
    int      n;

    va_start(ap, fmt);
    n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        UART_SendString(buf);
    }
}

/* 有符号温度按“整数.小数”输出，避免依赖浮点 printf */
static void send_env(uint8_t seq, const dht_sample_t *s)
{
    send_line("ENV,%u,%u.%u,%u.%u,OK\r\n",
              (unsigned)seq,
              (unsigned)s->temp_int, (unsigned)s->temp_dec,
              (unsigned)s->humi_int, (unsigned)s->humi_dec);
}

/* ======================================================================= */
/* 界面                                                                     */
/* ======================================================================= */
#define UI_TITLE_Y    6
#define UI_TIME_Y     26
#define UI_TIME_SCALE 3u
#define UI_DATE_Y     82
#define UI_TEMP_Y     104
#define UI_HUMI_Y     140
#define UI_STAT_Y     176
#define UI_DIAG_Y     200

static void ui_draw_static(void)
{
    const char *title = "Spark DHT11  ·  Web Monitor";
    uint16_t tw = LCD_TextWidth(title, 1);

    LCD_Clear(COL_DARK);
    LCD_DrawString((uint16_t)((LCD_W - tw) / 2u), UI_TITLE_Y, title,
                   COL_CYAN, COL_DARK, 1);
    LCD_FillRect(14, 22, (uint16_t)(LCD_W - 15u), 23, COL_NAVY);

    LCD_DrawString(14, UI_TEMP_Y + 6, "TEMP", COL_GREY, COL_DARK, 1);
    LCD_DrawString(14, UI_HUMI_Y + 6, "HUMI", COL_GREY, COL_DARK, 1);
    LCD_FillRect(14, 168, (uint16_t)(LCD_W - 15u), 169, COL_NAVY);
}

static void ui_refresh(void)
{
    clock_time_t t;
    char         line[64];
    uint8_t      snap[8];
    uint16_t     key;

    Clock_Get(&t);

    /* 1) 大字体时间：秒变化才重画 */
    if (Clock_Seq() != s_ui_seq) {
        s_ui_seq = Clock_Seq();
        (void)snprintf(line, sizeof(line), "%02u:%02u:%02u",
                       (unsigned)t.hour, (unsigned)t.minute, (unsigned)t.second);
        LCD_DrawField(64, UI_TIME_Y, (uint16_t)(8u * 8u * UI_TIME_SCALE),
                      (uint16_t)(16u * UI_TIME_SCALE), line,
                      COL_WHITE, COL_DARK, UI_TIME_SCALE);
    }

    /* 2) 日期 + 星期：内容变化才重画（定宽字段，换短名词不残留） */
    (void)snprintf(line, sizeof(line), "%04u.%02u.%02u  %s",
                   (unsigned)t.year, (unsigned)t.month, (unsigned)t.day,
                   Clock_WeekdayName(t.weekday));
    if (strncmp(line, s_ui_date, sizeof(s_ui_date)) != 0) {
        (void)strncpy(s_ui_date, line, sizeof(s_ui_date) - 1u);
        s_ui_date[sizeof(s_ui_date) - 1u] = '\0';
        {
            uint16_t tw2 = LCD_TextWidth(line, 1);
            uint16_t x0  = (uint16_t)(52u + ((216u - tw2) / 2u));
            LCD_DrawField(52, UI_DATE_Y, 216, 16, line, COL_CYAN, COL_DARK, 1);
            LCD_DrawString(x0, UI_DATE_Y, line, COL_CYAN, COL_DARK, 1);
        }
    }

    /* 3) 温湿度：样本或有效期变化才重画 */
    snap[0] = s_st.valid;
    snap[1] = s_st.status;
    snap[2] = s_st.temp_int;
    snap[3] = s_st.temp_dec;
    snap[4] = s_st.humi_int;
    snap[5] = s_st.humi_dec;
    snap[6] = 0u;
    snap[7] = 0u;
    if (memcmp(snap, s_ui_sample, sizeof(snap)) != 0) {
        memcpy(s_ui_sample, snap, sizeof(snap));
        if (s_st.valid != 0u) {
            (void)snprintf(line, sizeof(line), "%u.%u C",
                           (unsigned)s_st.temp_int, (unsigned)s_st.temp_dec);
            LCD_DrawField(64, UI_TEMP_Y, 150, 32, line, COL_WHITE, COL_DARK, 2);
            (void)snprintf(line, sizeof(line), "%u.%u %%RH",
                           (unsigned)s_st.humi_int, (unsigned)s_st.humi_dec);
            LCD_DrawField(64, UI_HUMI_Y, 180, 32, line, COL_WHITE, COL_DARK, 2);
        } else {
            LCD_DrawField(64, UI_TEMP_Y, 150, 32, "--.- C", COL_GREY, COL_DARK, 2);
            LCD_DrawField(64, UI_HUMI_Y, 180, 32, "--.- %RH", COL_GREY, COL_DARK, 2);
        }
    }

    /* 4) 采集状态行 */
    key = (uint16_t)(((uint16_t)s_st.status << 8) | s_st.valid);
    if (key != s_ui_stat_key) {
        s_ui_stat_key = key;
        if (s_st.valid == 0u) {
            (void)snprintf(line, sizeof(line), "DHT11 : WAITING");
            LCD_DrawField(14, UI_STAT_Y, 292, 16, line, COL_YELLOW, COL_DARK, 1);
        } else if (s_st.status == DHT_OK) {
            (void)snprintf(line, sizeof(line), "DHT11 : OK   ENV #%u",
                           (unsigned)s_st.env_seq);
            LCD_DrawField(14, UI_STAT_Y, 292, 16, line, COL_GREEN, COL_DARK, 1);
        } else {
            (void)snprintf(line, sizeof(line), "DHT11 : ERROR %u  keep last",
                           (unsigned)s_st.status);
            LCD_DrawField(14, UI_STAT_Y, 292, 16, line, COL_YELLOW, COL_DARK, 1);
        }
    }

    /* 5) 串口诊断行 */
    key = (uint16_t)(s_st.pkt_ok ^ (s_st.pkt_bad << 8) ^ (s_st.rx_count << 4));
    if (key != s_ui_diag_key) {
        s_ui_diag_key = key;
        (void)snprintf(line, sizeof(line), "UART 115200  PKT ok %u bad %u  ack %u",
                       (unsigned)s_st.pkt_ok, (unsigned)s_st.pkt_bad,
                       (unsigned)s_st.ack_count);
        LCD_DrawField(14, UI_DIAG_Y, 292, 16, line, COL_GREY, COL_DARK, 1);
    }
}

/* ======================================================================= */
/* 串口协议                                                                 */
/* ======================================================================= */
void App_RxByte(uint8_t b)
{
    uint16_t next = (uint16_t)((s_head + 1u) & RXQ_MASK);

    if (next == s_tail) {
        s_drop++;
        return;
    }
    s_q[s_head] = b;
    s_head = next;
}

uint8_t App_QueueCount(void)
{
    return (uint8_t)((s_head - s_tail) & RXQ_MASK);
}

uint8_t App_PopByte(void)
{
    uint8_t b;

    if (s_tail == s_head) {
        return 0u;
    }
    b = s_q[s_tail];
    s_tail = (uint16_t)((s_tail + 1u) & RXQ_MASK);
    return b;
}

/* 处理一个下行字节：先应答，再组包；7 字节齐了才校验并回 TIME */
static void app_feed_byte(uint8_t b)
{
    s_st.rx_count++;
    s_st.ack_count = (uint8_t)(s_st.ack_count + 1u);
    send_line("ACK,%u\r\n", (unsigned)s_st.ack_count);

    s_pkt[s_pos++] = b;
    if (s_pos < PKT_LEN) {
        return;
    }
    s_pos = 0u;     /* 不论合法与否，一组用完即归零（无帧头，不做重同步） */

    {
        uint16_t year    = (uint16_t)(2000u + (uint16_t)s_pkt[0]);
        uint8_t  month   = s_pkt[1];
        uint8_t  day     = s_pkt[2];
        uint8_t  weekday = s_pkt[3];
        uint8_t  hour    = s_pkt[4];
        uint8_t  minute  = s_pkt[5];
        uint8_t  second  = s_pkt[6];

        if (Clock_Apply(year, month, day, weekday, hour, minute, second)) {
            if (s_st.pkt_ok < 0xFFFFu) s_st.pkt_ok++;
            send_line("TIME,OK\r\n");
        } else {
            if (s_st.pkt_bad < 0xFFFFu) s_st.pkt_bad++;
            send_line("TIME,INVALID\r\n");
        }
    }
}

/* ======================================================================= */
/* 采集                                                                     */
/* ======================================================================= */
static void app_do_sample(void)
{
    uint8_t rc = Dht_Read(&s_sample);

    s_has_read = 1u;
    if (rc == DHT_OK) {
        s_st.valid     = 1u;
        s_st.status    = DHT_OK;
        s_st.temp_int  = s_sample.temp_int;
        s_st.temp_dec  = s_sample.temp_dec;
        s_st.humi_int  = s_sample.humi_int;
        s_st.humi_dec  = s_sample.humi_dec;
        s_st.env_seq   = (uint8_t)((s_st.env_seq + 1u) % (ENV_SEQ_MAX + 1u));
        if (s_st.env_count < 0xFFFFu) s_st.env_count++;
        send_env(s_st.env_seq, &s_sample);
    } else {
        /* 失败：保留上次有效读数与界面显示，只把状态置为错误 */
        s_st.status   = rc;
        s_st.last_err = rc;
        if (s_st.err_count < 0xFFFFu) s_st.err_count++;
        send_line("ERR,DHT11,%u\r\n", (unsigned)rc);
    }
}

/* ======================================================================= */
/* 生命周期                                                                 */
/* ======================================================================= */
void App_Init(void)
{
    uint16_t i;

    s_head = 0u;
    s_tail = 0u;
    s_drop = 0u;
    for (i = 0u; i < RXQ_SIZE; i++) {
        s_q[i] = 0u;
    }
    memset(&s_st, 0, sizeof(s_st));
    memset(&s_sample, 0, sizeof(s_sample));
    memset(s_ui_sample, 0xFF, sizeof(s_ui_sample));
    s_ui_seq  = 0xFFFFFFFFu;
    s_pos     = 0u;
    s_uptime_s = 0u;
    s_since_read = 0u;
    s_has_read = 0u;
    s_dht_req = 0u;

    UART_SendString("Hello World\r\n");        /* 先发：证明程序已进 App_Init */

    g_bc = 1u; LCD_Init();
    g_bc = 2u; SEG_Init();
    g_bc = 3u; Dht_Init();
    g_bc = 4u; Key_Init();
    g_bc = 5u; Clock_Init();
    g_bc = 6u; ui_draw_static();
    g_bc = 7u; ui_refresh();
    g_bc = 8u;
}

void App_OnSecondTick(void)
{
    Clock_Tick1s();

    if (s_uptime_s < 255u) {
        s_uptime_s++;
    }

    /* 上电等待 ≥2 s；之后每 2 s 请求一次采集（DHT11 要求间隔 ≥2 s） */
    if (s_has_read == 0u) {
        if (s_uptime_s >= DHT_POWERUP_S) {
            s_dht_req = 1u;
        }
    } else if (++s_since_read >= DHT_INTERVAL_S) {
        s_since_read = 0u;
        s_dht_req = 1u;
    }
}

void App_Task(void)
{
    clock_time_t t;
    uint8_t      q;

    /* 1) 串口：一次处理队列里的字节（超时保护：最多 32 个，避免饿死显示） */
    q = App_QueueCount();
    if (q > 32u) {
        q = 32u;
    }
    while (q-- > 0u) {
        uint8_t b;
        __disable_irq();
        b = App_PopByte();
        __enable_irq();
        app_feed_byte(b);
    }

    /* 2) 采集请求 */
    if (s_dht_req != 0u) {
        s_dht_req = 0u;
        app_do_sample();
    }

    /* 3) 按键调时分秒 */
    if (Key_TakePress(KEY_HOUR)) Clock_Adjust(0u);
    if (Key_TakePress(KEY_MIN))  Clock_Adjust(1u);
    if (Key_TakePress(KEY_SEC))  Clock_Adjust(2u);

    /* 4) 数码管跟随软件时钟（变化才写，减少与扫描中断的争用） */
    Clock_Get(&t);
    {
        static uint8_t last[3] = { 0xFFu, 0xFFu, 0xFFu };
        if (t.hour != last[0] || t.minute != last[1] || t.second != last[2]) {
            last[0] = t.hour;
            last[1] = t.minute;
            last[2] = t.second;
            SEG_SetTime(t.hour, t.minute, t.second);
        }
    }

    /* 5) 界面局部刷新 */
    ui_refresh();
}

const app_state_t *App_State(void)
{
    return &s_st;
}
