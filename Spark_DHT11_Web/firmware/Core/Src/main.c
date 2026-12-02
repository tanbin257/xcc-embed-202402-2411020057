/**
  ******************************************************************************
  * @file    main.c
  * @brief   Spark_DHT11_Web：LCD 温湿度与软件时钟 + 数码管 + 按键 + 串口上报。
  *
  * 数据通路：
  *   DHT11(PC13) ──┐
  *                 ├─► STM32 ──► LCD / 数码管（本地）
  *   按键 PE0/1/2 ─┘        └──► USART1(PA9) ─► USB ─► 上位机 HTTP 8765 ─► 手机
  *
  * 中断分工见 app.c 顶部说明；本文件只做初始化与主循环调度。
  ******************************************************************************
  */
/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c
  * @brief   Lab: serial telemetry + phone web monitor (STM32F407ZET6)
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "gpio.h"
#include "fsmc.h"
#include "usart.h"
#include "tim.h"

/* USER CODE BEGIN Includes */
#include "app.h"
#include "app_config.h"
#include "key.h"
#include "seg.h"
/* USER CODE END Includes */

/* USER CODE BEGIN PV */
volatile uint32_t g_hclk_hz = 0u;      /* 断点观察：应为 168000000 */
volatile uint32_t g_loop_count = 0u;
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
/* USER CODE END PFP */

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();
  MX_FSMC_Init();
  MX_TIM6_Init();
  MX_TIM7_Init();
  MX_USART1_UART_Init();

  /* USER CODE BEGIN 2 */
  g_hclk_hz = HAL_RCC_GetHCLKFreq();

  App_Init();          /* Hello World + 界面首帧 + 外设模块初始化 */
  UART_StartRx();      /* 启动第一次串口接收（之后由回调续订） */

  TIM7_Start();        /* 1 kHz：数码管扫描 + 按键消抖 */
  TIM6_Start();        /* 1 Hz ：软件时钟 + 采集节拍 */
  /* USER CODE END 2 */

  while (1)
  {
    /* USER CODE BEGIN WHILE */
    App_Task();        /* 收包 / 采集 / 按键 / 界面刷新 */
    g_loop_count++;
    /* USER CODE END WHILE */
  }
}

/**
  * @brief System Clock Configuration：HSE 8 MHz → SYSCLK 168 MHz
  *        AHB 168 / APB1 42（TIM 84）/ APB2 84
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState       = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState   = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource  = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM       = 4;
  RCC_OscInitStruct.PLL.PLLN       = 168;
  RCC_OscInitStruct.PLL.PLLP       = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ       = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK
                                   | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/**
  * @brief  TIM6（1 Hz）/ TIM7（1 kHz）更新中断回调
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) {
    App_OnSecondTick();       /* 走秒 + 每 2 s 置采集请求 */
  } else if (htim->Instance == TIM7) {
    SEG_ScanISR();            /* 数码管刷新一位 */
    Key_Scan1ms();            /* 按键 1 ms 采样消抖 */
  }
}

/* USER CODE END 4 */

void Error_Handler(void)
{
  __disable_irq();
  while (1)
  {
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
  (void)file;
  (void)line;
}
#endif
