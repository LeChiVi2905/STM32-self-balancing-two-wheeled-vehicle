#ifndef USBD_CONF_H
#define USBD_CONF_H

#include "stm32f4xx_hal.h"
#include <string.h>

#define USBD_MAX_NUM_INTERFACES     2U
#define USBD_MAX_NUM_CONFIGURATION 1U
#define USBD_SELF_POWERED           0U
#define USBD_DEBUG_LEVEL            0U
#define USBD_malloc                UsbCdc_Allocate
#define USBD_free                  UsbCdc_Free
#define USBD_memset                memset
#define USBD_memcpy                memcpy
#define USBD_Delay                 HAL_Delay

void *UsbCdc_Allocate(uint32_t size);
void UsbCdc_Free(void *memory);

#endif
