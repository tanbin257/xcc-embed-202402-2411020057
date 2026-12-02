/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : Main program body
  ******************************************************************************
  * @attention
  *
  * Copyright (c) 2026 STMicroelectronics.
  * All rights reserved.
  *
  * This software is licensed under terms that can be found in the LICENSE file
  * in the root directory of this software component.
  * If no LICENSE file comes with this software, it is provided AS-IS.
  *
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "tim.h"
#include "gpio.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */

/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
#define BREATH_STEP     4     // 呼吸灯步长：每次CCR变化量
#define BREATH_INTERVAL 5     // 呼吸灯更新间隔：每5ms调整一次亮度
#define BLINK_INTERVAL  200   // 闪烁灯翻转间隔：每200ms切换亮灭
#define KEY_DEBOUNCE_MS 20    // 按键消抖时间：20ms
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
// 系统运行状态
volatile uint8_t  work_mode = 0;         // 工作模式：0-常亮，1-闪烁，2-呼吸（上电默认常亮）
volatile uint32_t sys_tick_ms = 0;       // 系统毫秒时基，由TIM6中断累加
volatile uint8_t  key_press_flag = 0;    // 按键有效按下标志，消抖完成后置1，主循环清零

// 呼吸灯状态变量
volatile uint16_t breath_ccr = 0;        // 呼吸灯当前CCR值
volatile uint8_t  breath_dir = 0;        // 呼吸方向：0=渐亮（CCR增加），1=渐暗（CCR减少）
volatile uint32_t breath_last_tick = 0;  // 上一次更新呼吸灯的时间戳

// 闪烁灯状态变量
volatile uint8_t  blink_state = 0;       // 闪烁状态：0=灭，1=亮
volatile uint32_t blink_last_tick = 0;   // 上一次翻转闪烁状态的时间戳
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */

/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */
/**
  * @brief  TIM周期更新中断回调函数，TIM6每1ms触发一次
  * @param  htim 定时器句柄
  * @retval None
  */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if(htim->Instance == TIM6)
  {
    sys_tick_ms++; // 系统毫秒计数+1

    // ==================== 按键消抖处理 ====================
    static uint8_t key_debounce_cnt = 0;
    static uint8_t key_last_state = 1; // 1=按键松开，0=按键按下
    uint8_t key_current_state = HAL_GPIO_ReadPin(KEY1_GPIO_Port, KEY1_Pin);

    if(key_current_state == GPIO_PIN_RESET) // 当前检测到低电平（按键按下）
    {
      if(key_debounce_cnt < KEY_DEBOUNCE_MS)
      {
        key_debounce_cnt++;
      }
      else
      {
        // 连续20ms低电平，且上一状态为松开 → 确认一次有效按下
        if(key_last_state == 1)
        {
          key_press_flag = 1;
          key_last_state = 0;
        }
      }
    }
    else // 当前检测到高电平（按键松开）
    {
      key_debounce_cnt = 0;
      key_last_state = 1;
    }

    // ==================== 灯效逻辑处理 ====================
    switch(work_mode)
    {
      case 0: // 模式0：常亮
        __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, 800); // CCR=800，最大亮度
        break;

      case 1: // 模式1：闪烁
        if((sys_tick_ms - blink_last_tick) >= BLINK_INTERVAL)
        {
          blink_last_tick = sys_tick_ms;
          blink_state = !blink_state;
          if(blink_state == 1)
          {
            __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, 800); // 亮
          }
          else
          {
            __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, 0);   // 灭
          }
        }
        break;

      case 2: // 模式2：呼吸
        if((sys_tick_ms - breath_last_tick) >= BREATH_INTERVAL)
        {
          breath_last_tick = sys_tick_ms;
          if(breath_dir == 0) // 渐亮过程：CCR递增
          {
            breath_ccr += BREATH_STEP;
            if(breath_ccr >= 800)
            {
              breath_ccr = 800;
              breath_dir = 1; // 到达最大值，切换为渐暗
            }
          }
          else // 渐暗过程：CCR递减
          {
            breath_ccr -= BREATH_STEP;
            if(breath_ccr == 0)
            {
              breath_dir = 0; // 到达最小值，切换为渐亮
            }
          }
          __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, breath_ccr);
        }
        break;

      default:
        break;
    }
  }
}

/**
  * @brief  GPIO外部中断回调函数，按键下降沿触发
  * @param  GPIO_Pin 触发中断的引脚号
  * @retval None
  * @note   本回调仅响应中断事件，消抖与逻辑处理由TIM6时基完成，符合中断精简原则
  */
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if(GPIO_Pin == KEY1_Pin)
  {
    // 中断仅记录跳变事件，消抖和模式切换在定时中断与主循环中处理
  }
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{

  /* USER CODE BEGIN 1 */

  /* USER CODE END 1 */

  /* MCU Configuration--------------------------------------------------------*/

  /* Reset of all peripherals, Initializes the Flash interface and the Systick. */
  HAL_Init();

  /* USER CODE BEGIN Init */

  /* USER CODE END Init */

  /* Configure the system clock */
  SystemClock_Config();

  /* USER CODE BEGIN SysInit */

  /* USER CODE END SysInit */

  /* Initialize all configured peripherals */
  MX_GPIO_Init();
  MX_TIM6_Init();
  MX_TIM10_Init();
  /* USER CODE BEGIN 2 */
  // 启动TIM6更新中断，提供1ms系统时基
  HAL_TIM_Base_Start_IT(&htim6);
  // 启动TIM10通道1的PWM输出
  HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1);
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  while (1)
  {
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
    // 检测到有效按键按下，切换工作模式
    if(key_press_flag == 1)
    {
      key_press_flag = 0; // 清除按键标志

      // 模式循环切换：常亮 → 闪烁 → 呼吸 → 常亮
      work_mode++;
      if(work_mode > 2)
      {
        work_mode = 0;
      }

      // 切换模式时重置对应状态，避免状态残留
      switch(work_mode)
      {
        case 1: // 进入闪烁模式，重置闪烁计时
          blink_last_tick = sys_tick_ms;
          blink_state = 1;
          break;

        case 2: // 进入呼吸模式，重置呼吸状态
          breath_last_tick = sys_tick_ms;
          breath_ccr = 0;
          breath_dir = 0;
          break;

        default:
          break;
      }
    }
  }
  /* USER CODE END 3 */
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  /** Configure the main internal regulator output voltage
  */
  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  /** Initializes the RCC Oscillators according to the specified parameters
  * in the RCC_OscInitTypeDef structure.
  */
  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSE;
  RCC_OscInitStruct.HSEState = RCC_HSE_ON;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSE;
  RCC_OscInitStruct.PLL.PLLM = 25;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ = 4;
  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  /** Initializes the CPU, AHB and APB buses clocks
  */
  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK|RCC_CLOCKTYPE_SYSCLK
                              |RCC_CLOCKTYPE_PCLK1|RCC_CLOCKTYPE_PCLK2;
  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV4;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV2;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_5) != HAL_OK)
  {
    Error_Handler();
  }
}

/* USER CODE BEGIN 4 */

/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  /* User can add his own implementation to report the HAL error return state */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef USE_FULL_ASSERT
/**
  * @brief  Reports the name of the source file and the source line number
  *         where the assert_param error has occurred.
  * @param  file: pointer to the source file name
  * @param  line: assert_param error line source number
  * @retval None
  */
void assert_failed(uint8_t *file, uint32_t line)
{
  /* USER CODE BEGIN 6 */
  /* User can add his own implementation to report the file name and line number,
     ex: printf("Wrong parameters value: file %s on line %d\r\n", file, line) */
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
