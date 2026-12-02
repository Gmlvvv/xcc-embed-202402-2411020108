/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file    main.c
  * @brief   实验4：PWM调光呼吸灯，K1(PE0) 按一下切换一种模式，循环
  *          常亮 -> 闪烁 -> 呼吸 -> 常亮 ...
  *          HSI 内部时钟 168MHz，TIM10_CH1(PB8) PWM，TIM6 1ms 节拍
  ******************************************************************************
  */
/* USER CODE END Header */

#include "main.h"
#include "tim.h"
#include "gpio.h"

/* USER CODE BEGIN PD */
#define PWM_MAX              800u     /* CCR 满量程 = ARR+1 */
#define BREATH_STEP          4        /* 每 5ms 改变 4，800/4=200步 -> 单程1s -> 全程2s */
#define BREATH_MS            5u
#define BLINK_MS             500u     /* 半周期 500ms，完整 1s */
#define KEY_DEBOUNCE_MS      20u      /* 连续 20ms 判定按下/释放 */
/* USER CODE END PD */

/* USER CODE BEGIN PV */
volatile uint32_t tick_ms   = 0;      /* TIM6 每 1ms +1 */
volatile uint8_t  key_event = 0;      /* EXTI 置 1，主循环取走清零 */

typedef enum { MODE_CONST = 0, MODE_BLINK = 1, MODE_BREATH = 2 } LedMode;
static LedMode  s_mode      = MODE_CONST;
static uint16_t s_ccr       = PWM_MAX;
static int8_t   s_dir       = 1;
static uint8_t  s_blink_on  = 1;
static uint32_t s_t_blink   = 0;
static uint32_t s_t_breath  = 0;

typedef enum { KEY_IDLE = 0, KEY_PRESS_DEB, KEY_WAIT_RELEASE } KeyState;
static KeyState s_kstate = KEY_IDLE;
static uint32_t s_ktime  = 0;
/* USER CODE END PV */

void SystemClock_Config(void);

/* USER CODE BEGIN PFP */
static void Led_SetMode(LedMode m);
static void Led_Task(uint32_t now);
static void Key_Task(uint32_t now);
static uint8_t Key_TakeEvent(void);
/* USER CODE END PFP */

int main(void)
{
  HAL_Init();
  SystemClock_Config();

  MX_GPIO_Init();
  MX_TIM6_Init();
  MX_TIM10_Init();

  /* USER CODE BEGIN 2 */
  HAL_TIM_PWM_Start(&htim10, TIM_CHANNEL_1);   /* 启动 PWM */
  Led_SetMode(MODE_CONST);                     /* 上电默认常亮 */
  HAL_TIM_Base_Start_IT(&htim6);               /* 启动 1ms 节拍 */
  /* USER CODE END 2 */

  /* USER CODE BEGIN WHILE */
  uint32_t last = 0;
  while (1)
  {
    if (tick_ms != last)      /* 每 1ms 跑一次任务，不阻塞 */
    {
      last = tick_ms;
      Key_Task(tick_ms);
      Led_Task(tick_ms);
    }
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
  }
  /* USER CODE END 3 */
}

/* ======================= 灯效 ======================= */
/* USER CODE BEGIN 4 */
static void Led_SetMode(LedMode m)
{
  uint32_t now = tick_ms;

  s_mode     = m;
  s_t_blink  = now;
  s_t_breath = now;

  switch (m)
  {
    case MODE_CONST:                 /* 常亮 */
      s_ccr = PWM_MAX;
      break;
    case MODE_BLINK:                 /* 闪烁：先亮 */
      s_blink_on = 1;
      s_ccr      = PWM_MAX;
      break;
    case MODE_BREATH:               /* 呼吸：从最暗开始变亮 */
      s_ccr = 0;
      s_dir = 1;
      break;
  }
  __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, s_ccr);
}

static void Led_Task(uint32_t now)
{
  int16_t next;

  switch (s_mode)
  {
    case MODE_CONST:
      break;

    case MODE_BLINK:
      if (now - s_t_blink >= BLINK_MS)
      {
        s_t_blink  = now;
        s_blink_on = !s_blink_on;
        s_ccr      = s_blink_on ? PWM_MAX : 0;
        __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, s_ccr);
      }
      break;

    case MODE_BREATH:
      if (now - s_t_breath >= BREATH_MS)
      {
        s_t_breath = now;
        next = (int16_t)s_ccr + (int16_t)s_dir * (int16_t)BREATH_STEP;
        if (next >= (int16_t)PWM_MAX) { next = (int16_t)PWM_MAX; s_dir = -1; }
        if (next <= 0)                { next = 0;                s_dir = 1;  }
        s_ccr = (uint16_t)next;
        __HAL_TIM_SET_COMPARE(&htim10, TIM_CHANNEL_1, s_ccr);
      }
      break;
  }
}

/* ======================= 按键消抖 ======================= */
static uint8_t Key_TakeEvent(void)
{
  uint8_t e;
  __disable_irq();
  e = key_event;
  key_event = 0;
  __enable_irq();
  return e;
}

static void Key_Task(uint32_t now)
{
  GPIO_PinState pin = HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_0);

  switch (s_kstate)
  {
    case KEY_IDLE:
      /* 收到下降沿候选事件，或者直接检测到低电平，都进入消抖 */
      if (Key_TakeEvent() || (pin == GPIO_PIN_RESET))
      {
        s_kstate = KEY_PRESS_DEB;
        s_ktime  = now;
      }
      break;

    case KEY_PRESS_DEB:
      if (pin == GPIO_PIN_RESET)
      {
        if (now - s_ktime >= KEY_DEBOUNCE_MS)   /* 连续 20ms 低电平 → 确认一次按下 */
        {
          Led_SetMode((LedMode)((s_mode + 1) % 3));   /* 只切一次！ */
          s_kstate = KEY_WAIT_RELEASE;
          Key_TakeEvent();                            /* 清掉抖动残留事件 */
        }
      }
      else
      {
        s_ktime = now;                            /* 出现高电平 → 重新计低电平时间 */
      }
      break;

    case KEY_WAIT_RELEASE:
      if (pin == GPIO_PIN_SET)
      {
        if (now - s_ktime >= KEY_DEBOUNCE_MS)     /* 连续 20ms 高电平 → 确认释放 */
        {
          s_kstate = KEY_IDLE;
          Key_TakeEvent();
        }
      }
      else
      {
        s_ktime = now;                            /* 还在按住，计时清零 */
      }
      break;
  }
}

/* ======================= HAL 回调 ======================= */
void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6)
  {
    tick_ms++;
  }
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  if (GPIO_Pin == GPIO_PIN_0)
  {
    key_event = 1;      /* 只记事件，不消抖、不跑灯效 */
  }
}
/* USER CODE END 4 */

/* ======================= 时钟：HSI 16MHz -> 168MHz ======================= */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE1);

  RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState        = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource       = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM            = 16;
  RCC_OscInitStruct.PLL.PLLN            = 336;
  RCC_OscInitStruct.PLL.PLLP            = RCC_PLLP_DIV2;
  RCC_OscInitStruct.PLL.PLLQ            = 7;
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
}
#endif
