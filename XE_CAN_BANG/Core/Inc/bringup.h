#ifndef BRINGUP_H
#define BRINGUP_H

#include "stm32f4xx_hal.h"

typedef enum
{
    IMU_NOT_CHECKED,
    IMU_READY,
    IMU_SPI_ERROR,
    IMU_WRONG_ID,
    IMU_WRONG_CONFIG
} BringupImuStatus;

typedef struct
{
    int64_t left_count;
    int64_t right_count;
    float accel_g[3];
    float gyro_dps[3];
    uint32_t imu_samples;
    uint32_t imu_transfer_errors;
    uint32_t imu_last_sample_ms;
    BringupImuStatus imu_status;
    uint8_t imu_who_am_i;
    uint32_t imu_bank_readback;
    uint32_t imu_gyro_config_readback;
    uint32_t imu_accel_config_readback;
} BringupData;

/* Inspect this symbol through SWD while the firmware runs. */
extern volatile BringupData bench;

void Bringup_HoldMotorsLow(void);
HAL_StatusTypeDef Bringup_StartZeroPwm(TIM_HandleTypeDef *pwm);
HAL_StatusTypeDef Bringup_Start(SPI_HandleTypeDef *spi, TIM_HandleTypeDef *left,
                               TIM_HandleTypeDef *right);
void Bringup_Poll(void);

#endif
