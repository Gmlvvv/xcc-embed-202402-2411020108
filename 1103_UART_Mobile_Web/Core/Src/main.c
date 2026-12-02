/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : USART1 + DHT11 + LCD + 数码管 + 文本协议
  ******************************************************************************
  */
/* USER CODE END Header */
/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include "tim.h"
#include "usart.h"
#include "gpio.h"
#include "fsmc.h"

/* Private includes ----------------------------------------------------------*/
/* USER CODE BEGIN Includes */
#include "stdio.h"
#include "string.h"
#include "lcd.h"
#include "dht11.h"
/* USER CODE END Includes */

/* Private typedef -----------------------------------------------------------*/
/* USER CODE BEGIN PTD */

/* USER CODE END PTD */

/* Private define ------------------------------------------------------------*/
/* USER CODE BEGIN PD */
/* ===== 分层调试开关 ===== */
#define ENABLE_DHT        1
#define ENABLE_PROTOCOL   1

#define RX_BUF_LEN        64
#define DHT_PERIOD_MS     2000
#define DHT_POWERUP_MS    2000
#define DHT11_OK_VALUE    0
/* USER CODE END PD */

/* Private macro -------------------------------------------------------------*/
/* USER CODE BEGIN PM */

/* USER CODE END PM */

/* Private variables ---------------------------------------------------------*/

/* USER CODE BEGIN PV */
uint16_t *SEG_ADDR=(uint16_t *)(0x68000000);
uint8_t smgduan[10]={0xc0,0xf9,0xa4,0xb0,0x99,0x92,0x82,0xf8,0x80,0x90 };
uint8_t smgwei[6]={0xfe,0xfd,0xfb,0xf7,0xef,0xdf};
uint8_t hour=9,minute=30,second=25,ShowBuff[6];
uint8_t year=22,month=5,day=9,WeekIndex=1,DateFresh=0;
uint8_t TempStr[30];
char *WeekName[7]={"Monday","Tuesday","Wednesday","Thursday","Friday","Saturday","Sunday"};

/* DHT11 */
uint8_t dht_temp = 0;
uint8_t dht_humi = 0;
uint8_t dht_ok   = 0;
uint8_t dht_err  = 0;
uint32_t dht_tick = 0;
uint8_t dht_lcd_dirty = 1;

/* USART1 文本协议 */
uint8_t  rx_data;
volatile uint8_t  rx_buf[RX_BUF_LEN];
volatile uint16_t rx_idx = 0;
volatile uint8_t  rx_frame_ready = 0;
char     rx_line[RX_BUF_LEN];
/* USER CODE END PV */

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
/* USER CODE BEGIN PFP */
void DsgShowTime(void);
void UART_SendString(char *str);
uint8_t DaysInMonth(uint16_t y, uint8_t m);
uint8_t CalcWeek(uint16_t y, uint8_t m, uint8_t d);
void Process_Cmd(char *s);
void LCD_ShowDht(void);
/* USER CODE END PFP */

/* Private user code ---------------------------------------------------------*/
/* USER CODE BEGIN 0 */

void UART_SendString(char *str)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)str, (uint16_t)strlen(str), 100);
}

uint8_t DaysInMonth(uint16_t y, uint8_t m)
{
    uint8_t days[12] = {31,28,31,30,31,30,31,31,30,31,30,31};
    if(m < 1 || m > 12) return 0;
    if(m == 2)
    {
        if((y % 4 == 0 && y % 100 != 0) || (y % 400 == 0)) return 29;
    }
    return days[m-1];
}

uint8_t CalcWeek(uint16_t y, uint8_t m, uint8_t d)
{
    uint16_t k, j;
    uint8_t  h;
    if(m == 1 || m == 2) { m += 12; y -= 1; }
    k = y % 100;
    j = y / 100;
    h = (uint8_t)((d + (13 * (m + 1)) / 5 + k + k / 4 + j / 4 + 5 * j) % 7);
    if(h == 0) return 6;
    if(h == 1) return 7;
    return (uint8_t)(h - 1);
}

void Process_Cmd(char *s)
{
    int y = 0, mo = 0, d = 0, h = 0, mi = 0, sec = 0, wk = 0, n = 0;

    if(strstr(s, "TIME:") == s)
    {
        n = sscanf(s, "TIME:%d-%d-%d %d:%d:%d,%d", &y,&mo,&d,&h,&mi,&sec,&wk);
        if(n < 6) n = sscanf(s, "TIME:%d-%d-%d %d:%d:%d", &y,&mo,&d,&h,&mi,&sec);

        if(n >= 6 &&
           y  >= 2000 && y  <= 2099 &&
           mo >= 1    && mo <= 12   &&
           d  >= 1    && d  <= DaysInMonth((uint16_t)y,(uint8_t)mo) &&
           h  >= 0    && h  <= 23   &&
           mi >= 0    && mi <= 59   &&
           sec >= 0   && sec <= 59  &&
           (n < 7 || (wk >= 1 && wk <= 7)))
        {
            year   = (uint8_t)(y - 2000);
            month  = (uint8_t)mo;
            day    = (uint8_t)d;
            hour   = (uint8_t)h;
            minute = (uint8_t)mi;
            second = (uint8_t)sec;
            WeekIndex = (n >= 7) ? (uint8_t)wk : CalcWeek((uint16_t)y,(uint8_t)mo,(uint8_t)d);
            DateFresh = 1;
            UART_SendString("ACK\r\n");
        }
        else
        {
            UART_SendString("ERR:CMD\r\n");
        }
    }
    else
    {
        UART_SendString("ERR:CMD\r\n");
    }
}

void LCD_ShowDht(void)
{
    sprintf((char *)TempStr, "T:%2dC  H:%2d%%    ", dht_temp, dht_humi);
    LCD_ShowString(0, 24*8, TempStr, WHITE, BLUE, 24, 0);

    if(dht_ok == 0)   sprintf((char *)TempStr, "DHT11: NO DATA   ");
    else if(dht_err)  sprintf((char *)TempStr, "DHT11: ERROR     ");
    else              sprintf((char *)TempStr, "DHT11: OK        ");
    LCD_ShowString(0, 24*9, TempStr, WHITE, BLUE, 24, 0);
}
/* USER CODE END 0 */

/**
  * @brief  The application entry point.
  * @retval int
  */
int main(void)
{
  /* USER CODE BEGIN 1 */
  uint8_t i;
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
  MX_FSMC_Init();
  MX_TIM6_Init();
  MX_TIM7_Init();
  MX_USART1_UART_Init();
  /* USER CODE BEGIN 2 */
  __HAL_RCC_GPIOC_CLK_ENABLE();       /* DHT11 位带操作依赖 GPIOC 时钟 */
  LCD_Init();

  HAL_TIM_Base_Start_IT(&htim6);
  HAL_TIM_Base_Start_IT(&htim7);
  HAL_UART_Receive_IT(&huart1, &rx_data, 1);
  dht_tick = HAL_GetTick();           /* 上电后先等 2s 才开始读 DHT11 */
  /* USER CODE END 2 */

  /* Infinite loop */
  /* USER CODE BEGIN WHILE */
  printf("Hello World!\n");

  for(i=0;i<5;i++)
    LCD_ShowString(0,24*i,(u8 *)"                           ",BLUE,WHITE,24,0);
  LCD_ShowString(4,24*1,(u8 *)"USART Between PC and STM32",BLUE,WHITE,24,0);

  for(i=5;i<10;i++)
    LCD_ShowString(0,24*i,(u8 *)"                           ",WHITE,BLUE,24,0);

  sprintf((char *)TempStr,"20%02d-%02d-%02d   %s",year,month,day,WeekName[WeekIndex-1]);
  LCD_ShowString(40,24*7,TempStr,WHITE,BLUE,24,0);
  LCD_ShowDht();

  while (1)
  {
    ShowBuff[0]=hour/10;ShowBuff[1]=hour%10;
    ShowBuff[2]=minute/10;ShowBuff[3]=minute%10;
    ShowBuff[4]=second/10;ShowBuff[5]=second%10;

    if(DateFresh==1)
    {
      sprintf((char *)TempStr,"20%02d-%02d-%02d   %s",year,month,day,WeekName[WeekIndex-1]);
      LCD_ShowString(40,24*7,TempStr,WHITE,BLUE,24,0);
      DateFresh=0;
    }

    sprintf((char *)TempStr," %02d:%02d:%02d ",hour,minute,second);
    LCD_ShowString(32*2+16,24*2+16,TempStr,RED,GREEN,32,0);
    /* USER CODE END WHILE */

    /* USER CODE BEGIN 3 */
#if ENABLE_PROTOCOL
    if(rx_frame_ready)
    {
      rx_frame_ready = 0;
      Process_Cmd(rx_line);
    }
#endif

#if ENABLE_DHT
    if(HAL_GetTick() - dht_tick >= DHT_PERIOD_MS)
    {
      uint8_t t = 0, h = 0, ret;
      char txbuf[24];

      dht_tick = HAL_GetTick();
      ret = DHT11_Read_Data(&t, &h);

      if(ret == DHT11_OK_VALUE)
      {
        dht_temp = t;  dht_humi = h;
        dht_ok = 1;    dht_err = 0;
        sprintf(txbuf,"ENV:%d,%d\r\n", dht_temp, dht_humi);
        UART_SendString(txbuf);
      }
      else
      {
        dht_err = 1;
        UART_SendString("ERR\r\n");
      }
      dht_lcd_dirty = 1;
    }
#endif

    if(dht_lcd_dirty)
    {
      dht_lcd_dirty = 0;
      LCD_ShowDht();
    }
  }                                  /* while(1) 的右括号（原来缺的就是这个） */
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
  RCC_OscInitStruct.PLL.PLLM = 4;
  RCC_OscInitStruct.PLL.PLLN = 168;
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

void DsgShowTime(void)
{
   uint16_t i;
  *SEG_ADDR=(smgwei[0]<<8)+smgduan[hour/10];
  for(i=0;i<2000;i++);
  *SEG_ADDR=(smgwei[1]<<8)+(smgduan[hour%10]&0x7f);
  for(i=0;i<2000;i++);
  *SEG_ADDR=(smgwei[2]<<8)+smgduan[minute/10];
  for(i=0;i<2000;i++);
  *SEG_ADDR=(smgwei[3]<<8)+(smgduan[minute%10]&0x7f);
  for(i=0;i<2000;i++);
  *SEG_ADDR=(smgwei[4]<<8)+smgduan[second/10];
  for(i=0;i<2000;i++);
  *SEG_ADDR=(smgwei[5]<<8)+smgduan[second%10];
  for(i=0;i<2000;i++);
}

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
  HAL_Delay(15);
  if(HAL_GPIO_ReadPin(GPIOE,GPIO_Pin)==GPIO_PIN_RESET)
  {
    if(GPIO_Pin==GPIO_PIN_0) { if(++hour==24)   hour=0;   }
    if(GPIO_Pin==GPIO_PIN_1) { if(++minute==60) minute=0; }
    if(GPIO_Pin==GPIO_PIN_2) { if(++second==60) second=0; }
  }
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  static uint8_t FreshenIndex=0;
  if(htim->Instance==TIM6)
  {
    if(++second==60)
    {
      second=0;
      if(++minute==60)
      {
        minute=0;
        if(++hour==24) hour=0;
      }
    }
  }
  if(htim->Instance==TIM7)
  {
    if(FreshenIndex==1||FreshenIndex==3)
      *SEG_ADDR=(smgwei[FreshenIndex]<<8)+(smgduan[ShowBuff[FreshenIndex]]&0x7f);
    else
      *SEG_ADDR=(smgwei[FreshenIndex]<<8)+(smgduan[ShowBuff[FreshenIndex]]);
    if(++FreshenIndex==6) FreshenIndex=0;
  }
}

int fputc(int ch,FILE *f)
{
  HAL_UART_Transmit(&huart1,(uint8_t *)&ch,1,1000);
  return ch;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
  if(huart->Instance == USART1)
  {
    if(rx_data == '\r' || rx_data == '\n')
    {
      if(rx_idx > 0 && rx_frame_ready == 0)
      {
        uint16_t n = rx_idx, j;
        for(j=0;j<n;j++) rx_line[j] = (char)rx_buf[j];
        rx_line[n] = '\0';
        rx_frame_ready = 1;
      }
      rx_idx = 0;
    }
    else
    {
      if(rx_idx < RX_BUF_LEN - 1) rx_buf[rx_idx++] = rx_data;
      else                       rx_idx = 0;
    }
    HAL_UART_Receive_IT(&huart1, &rx_data, 1);
  }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
  if(huart->Instance == USART1)
  {
    __HAL_UART_CLEAR_OREFLAG(huart);
    HAL_UART_Receive_IT(&huart1, &rx_data, 1);
  }
}
/* USER CODE END 4 */

/**
  * @brief  This function is executed in case of error occurrence.
  * @retval None
  */
void Error_Handler(void)
{
  /* USER CODE BEGIN Error_Handler_Debug */
  __disable_irq();
  while (1)
  {
  }
  /* USER CODE END Error_Handler_Debug */
}

#ifdef  USE_FULL_ASSERT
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
  /* USER CODE END 6 */
}
#endif /* USE_FULL_ASSERT */
