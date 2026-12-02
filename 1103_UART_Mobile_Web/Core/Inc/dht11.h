#ifndef _dht11_H
#define _dht11_H

#include "main.h"

#define DHT11 (GPIO_PIN_13) //PC13
#define GPIO_DHT11 GPIOC

#define DHT11_DQ_IN  PCin(13)	  // ‰»Î
#define DHT11_DQ_OUT PCout(13)  // ‰≥ˆ

void DHT11_IO_OUT(void);
void DHT11_IO_IN(void);
uint8_t DHT11_Init(void);
void DHT11_Rst(void);
uint8_t DHT11_Check(void);
uint8_t DHT11_Read_Bit(void);
uint8_t DHT11_Read_Byte(void);
uint8_t DHT11_Read_Data(uint8_t *temp,uint8_t *humi);


#endif
