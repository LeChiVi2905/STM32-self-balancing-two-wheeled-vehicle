#ifndef ROBOT_H
#define ROBOT_H

#include "stm32f4xx_hal.h"

void Robot_Start(TIM_HandleTypeDef *pwm);
void Robot_Poll(void);

#endif
