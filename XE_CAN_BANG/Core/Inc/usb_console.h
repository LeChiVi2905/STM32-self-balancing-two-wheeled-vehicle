#ifndef USB_CONSOLE_H
#define USB_CONSOLE_H

#include "stm32f4xx_hal.h"
#include <stdbool.h>

HAL_StatusTypeDef UsbConsole_Start(void);
uint32_t UsbConsole_Session(void);
bool UsbConsole_Read(uint8_t *byte);
bool UsbConsole_Write(const char *message);

#endif
