#include "main.h"

static void dl_ms(uint32_t ms)
{
  volatile uint32_t i;
  while (ms--)
  {
    for (i = 0; i < 4000; i++) { __NOP(); }
  }
}

static void __attribute__((constructor)) led_flow(void)
{
  uint32_t n, prev;

  RCC->CR |= RCC_CR_HSION;
  while ((RCC->CR & RCC_CR_HSIRDY) == 0) { }
  RCC->CFGR &= ~RCC_CFGR_SW;
  while ((RCC->CFGR & RCC_CFGR_SWS) != RCC_CFGR_SWS_HSI) { }
  RCC->CR &= ~RCC_CR_PLLON;
  while (RCC->CR & RCC_CR_PLLRDY) { }
  FLASH->ACR &= ~FLASH_ACR_LATENCY;

  RCC->AHB1ENR |= RCC_AHB1ENR_GPIOBEN
                | RCC_AHB1ENR_GPIOEEN
                | RCC_AHB1ENR_GPIOFEN;

  GPIOB->MODER = 0x55555555U;
  GPIOE->MODER = 0x55555555U;
  GPIOF->MODER = 0x55555555U;

  /* 开局全灭一次，避免上有残留 */
  GPIOB->BSRR = 0x0000FFFFU;
  GPIOE->BSRR = 0x0000FFFFU;
  GPIOF->BSRR = 0x0000FFFFU;

  while (1)
  {
    for (n = 0; n < 8; n++)
    {
      prev = (n + 7U) % 8U;

      /* 一条指令：同时把上一颗拉高（灭）、当前颗拉低（亮） */
      GPIOB->BSRR = (((uint32_t)1U << n) << 16) | ((uint32_t)1U << prev);
      GPIOE->BSRR = (((uint32_t)1U << n) << 16) | ((uint32_t)1U << prev);
      GPIOF->BSRR = (((uint32_t)1U << n) << 16) | ((uint32_t)1U << prev);

      dl_ms(200);
    }
  }
}

int main(void)
{
  while (1) { }
}
