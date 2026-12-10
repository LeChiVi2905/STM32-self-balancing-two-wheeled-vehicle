#include "bringup.h"
#include "main.h"

#include <stdbool.h>

#define MOTOR_INPUTS (GPIO_PIN_6 | GPIO_PIN_7 | GPIO_PIN_8 | GPIO_PIN_9)
#define SAMPLE_INTERVAL_MS 5U
#define SPI_TIMEOUT_MS 2U

/* ICM-20948 register addresses, grouped by bank. */
#define REG_BANK_SEL 0x7FU
#define B0_WHO_AM_I 0x00U
#define B0_USER_CTRL 0x03U
#define B0_PWR_MGMT_1 0x06U
#define B0_PWR_MGMT_2 0x07U
#define B0_ACCEL_XOUT_H 0x2DU
#define B2_GYRO_SMPLRT_DIV 0x00U
#define B2_GYRO_CONFIG_1 0x01U
#define B2_ACCEL_SMPLRT_DIV_1 0x10U
#define B2_ACCEL_SMPLRT_DIV_2 0x11U
#define B2_ACCEL_CONFIG 0x14U

#define SPI_READ 0x80U
#define WHO_AM_I_VALUE 0xEAU
#define DISABLE_I2C 0x10U
#define RESET_SENSOR 0x80U
#define WAKE_AUTO_CLOCK 0x01U
#define BANK_2 (2U << 4)
#define BANK_SEL_MASK (3U << 4)
#define SENSOR_DIVIDER 4U
/* DLPFCFG = 3, FS_SEL = 1, FCHOICE = 1, as used in the AMR project. */
#define SENSOR_CONFIG ((3U << 3) | (1U << 1) | 1U)
#define SENSOR_CONFIG_MASK 0x3FU
#define ACCEL_LSB_PER_G 8192.0f
#define GYRO_LSB_PER_DPS 65.5f
#define MOTION_BYTES 12U

volatile BringupData bench;

static SPI_HandleTypeDef *imu_spi;
static TIM_HandleTypeDef *encoder_left;
static TIM_HandleTypeDef *encoder_right;
static uint32_t previous_left;
static uint16_t previous_right;
static uint32_t previous_sample_ms;
/* An ICM-20948 that resets (bump, supply dip) wakes up asleep and returns all-zero
   data while SPI still works. Detect that and re-initialise the sensor. */
#define ZERO_SAMPLES_LIMIT 20U        /* 100 ms of all-zero motion data */
#define RECOVERY_RETRY_MS 1000U
static uint32_t zero_samples;
static bool recovery_pending;
static uint32_t recovery_at_ms;

/* HAL_Delay that keeps the independent watchdog (about 100 ms) refreshed, so the
   sensor can be re-initialised while the firmware runs. Harmless before IWDG starts. */
static void ImuDelay(uint32_t ms)
{
    const uint32_t start = HAL_GetTick();
    while (HAL_GetTick() - start < ms)
    {
        IWDG->KR = 0xAAAAU;
    }
    IWDG->KR = 0xAAAAU;
}

static HAL_StatusTypeDef ImuTransfer(uint8_t *tx, uint8_t *rx, uint16_t length)
{
    HAL_GPIO_WritePin(IMU_CS_GPIO_Port, IMU_CS_Pin, GPIO_PIN_RESET);
    HAL_StatusTypeDef result = HAL_SPI_TransmitReceive(imu_spi, tx, rx, length,
                                                       SPI_TIMEOUT_MS);
    /* Hold CS low for at least 1 us after SCLK stops (500 ns minimum). */
    for (uint32_t cycles = SystemCoreClock / 1000000U; cycles > 0U; --cycles)
    {
        __NOP();
    }
    HAL_GPIO_WritePin(IMU_CS_GPIO_Port, IMU_CS_Pin, GPIO_PIN_SET);
    if (result != HAL_OK)
    {
        ++bench.imu_transfer_errors;
    }
    return result;
}

static HAL_StatusTypeDef ImuWrite(uint8_t reg, uint8_t value)
{
    uint8_t tx[] = {reg, value};
    uint8_t rx[sizeof(tx)];
    return ImuTransfer(tx, rx, sizeof(tx));
}

static HAL_StatusTypeDef ImuReadByte(uint8_t reg, uint8_t *value)
{
    uint8_t tx[] = {reg | SPI_READ, 0U};
    uint8_t rx[sizeof(tx)];
    HAL_StatusTypeDef result = ImuTransfer(tx, rx, sizeof(tx));
    if (result == HAL_OK)
    {
        *value = rx[1];
    }
    return result;
}

static BringupImuStatus ImuStart(void)
{
    uint8_t value;
    uint8_t bank;
    uint8_t gyro_config;
    uint8_t accel_config;
    /* Establish the SPI idle level while CS is high. */
    __HAL_SPI_ENABLE(imu_spi);
    ImuDelay(100U);

    if (ImuWrite(REG_BANK_SEL, 0U) != HAL_OK ||
        ImuReadByte(B0_WHO_AM_I, &value) != HAL_OK)
    {
        return IMU_SPI_ERROR;
    }
    bench.imu_who_am_i = value;
    if (value != WHO_AM_I_VALUE)
    {
        return IMU_WRONG_ID;
    }

    if (ImuWrite(B0_PWR_MGMT_1, RESET_SENSOR) != HAL_OK)
    {
        return IMU_SPI_ERROR;
    }
    ImuDelay(100U);

    if (ImuWrite(REG_BANK_SEL, 0U) != HAL_OK ||
        ImuWrite(B0_PWR_MGMT_1, WAKE_AUTO_CLOCK) != HAL_OK ||
        ImuWrite(B0_USER_CTRL, DISABLE_I2C) != HAL_OK ||
        ImuWrite(B0_PWR_MGMT_2, 0U) != HAL_OK)
    {
        return IMU_SPI_ERROR;
    }
    /* Let the sensors settle after leaving sleep before applying bank 2 settings. */
    ImuDelay(50U);

    if (ImuWrite(REG_BANK_SEL, BANK_2) != HAL_OK ||
        ImuReadByte(REG_BANK_SEL, &bank) != HAL_OK)
    {
        return IMU_SPI_ERROR;
    }
    bench.imu_bank_readback = bank;
    if ((bank & BANK_SEL_MASK) != BANK_2)
    {
        return IMU_WRONG_CONFIG;
    }

    if (ImuWrite(B2_GYRO_SMPLRT_DIV, SENSOR_DIVIDER) != HAL_OK ||
        ImuWrite(B2_GYRO_CONFIG_1, SENSOR_CONFIG) != HAL_OK ||
        ImuWrite(B2_ACCEL_SMPLRT_DIV_1, 0U) != HAL_OK ||
        ImuWrite(B2_ACCEL_SMPLRT_DIV_2, SENSOR_DIVIDER) != HAL_OK ||
        ImuWrite(B2_ACCEL_CONFIG, SENSOR_CONFIG) != HAL_OK ||
        ImuReadByte(B2_GYRO_CONFIG_1, &gyro_config) != HAL_OK ||
        ImuReadByte(B2_ACCEL_CONFIG, &accel_config) != HAL_OK ||
        ImuWrite(REG_BANK_SEL, 0U) != HAL_OK)
    {
        return IMU_SPI_ERROR;
    }
    bench.imu_gyro_config_readback = gyro_config;
    bench.imu_accel_config_readback = accel_config;
    if ((gyro_config & SENSOR_CONFIG_MASK) != SENSOR_CONFIG ||
        (accel_config & SENSOR_CONFIG_MASK) != SENSOR_CONFIG)
    {
        return IMU_WRONG_CONFIG;
    }
    ImuDelay(50U);
    return IMU_READY;
}

static int32_t Signed16(uint16_t value)
{
    return (value <= INT16_MAX) ? value : (int32_t)value - 65536;
}

static int32_t ImuWord(const uint8_t data[2])
{
    return Signed16((uint16_t)(((uint16_t)data[0] << 8) | data[1]));
}

static void ImuSample(uint32_t now)
{
    uint8_t tx[1U + MOTION_BYTES] = {B0_ACCEL_XOUT_H | SPI_READ};
    uint8_t rx[sizeof(tx)];
    if (ImuTransfer(tx, rx, sizeof(tx)) != HAL_OK)
    {
        return;
    }

    const uint8_t *data = &rx[1];
    bool all_zero = true;
    for (unsigned i = 0; i < MOTION_BYTES; ++i)
    {
        all_zero = all_zero && data[i] == 0U;
    }
    if (!all_zero)
    {
        zero_samples = 0U;
    }
    else if (++zero_samples >= ZERO_SAMPLES_LIMIT)
    {
        /* Count it as a transfer error so robot.c trips and stops the motors on its
           next poll; the sensor is re-initialised one sample period later. */
        zero_samples = 0U;
        bench.imu_status = IMU_WRONG_CONFIG;
        ++bench.imu_transfer_errors;
        recovery_pending = true;
        recovery_at_ms = now + SAMPLE_INTERVAL_MS;
        return;
    }
    for (unsigned axis = 0; axis < 3U; ++axis)
    {
        bench.accel_g[axis] = ImuWord(&data[2U * axis]) / ACCEL_LSB_PER_G;
        bench.gyro_dps[axis] = ImuWord(&data[6U + 2U * axis]) / GYRO_LSB_PER_DPS;
    }
    bench.imu_last_sample_ms = now;
    ++bench.imu_samples;
}

void Bringup_HoldMotorsLow(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    HAL_GPIO_WritePin(GPIOB, MOTOR_INPUTS, GPIO_PIN_RESET);
    GPIO_InitTypeDef gpio = {
        .Pin = MOTOR_INPUTS,
        .Mode = GPIO_MODE_OUTPUT_PP,
        .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_LOW
    };
    HAL_GPIO_Init(GPIOB, &gpio);
}

HAL_StatusTypeDef Bringup_StartZeroPwm(TIM_HandleTypeDef *pwm)
{
    const uint32_t channels[] = {TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3,
                                 TIM_CHANNEL_4};
    for (unsigned i = 0; i < sizeof(channels) / sizeof(channels[0]); ++i)
    {
        __HAL_TIM_SET_COMPARE(pwm, channels[i], 0U);
    }
    pwm->Instance->EGR = TIM_EGR_UG;
    for (unsigned i = 0; i < sizeof(channels) / sizeof(channels[0]); ++i)
    {
        HAL_StatusTypeDef result = HAL_TIM_PWM_Start(pwm, channels[i]);
        if (result != HAL_OK)
        {
            return result;
        }
    }
    return HAL_OK;
}

HAL_StatusTypeDef Bringup_Start(SPI_HandleTypeDef *spi, TIM_HandleTypeDef *left,
                               TIM_HandleTypeDef *right)
{
    if (HAL_TIM_Encoder_Start(left, TIM_CHANNEL_ALL) != HAL_OK ||
        HAL_TIM_Encoder_Start(right, TIM_CHANNEL_ALL) != HAL_OK)
    {
        return HAL_ERROR;
    }

    imu_spi = spi;
    encoder_left = left;
    encoder_right = right;
    bench.imu_status = ImuStart();
    previous_left = __HAL_TIM_GET_COUNTER(encoder_left);
    previous_right = (uint16_t)__HAL_TIM_GET_COUNTER(encoder_right);
    previous_sample_ms = HAL_GetTick();
    return HAL_OK;
}

void Bringup_Poll(void)
{
    uint32_t now = HAL_GetTick();
    if (now - previous_sample_ms < SAMPLE_INTERVAL_MS)
    {
        return;
    }
    previous_sample_ms = now;

    uint32_t left = __HAL_TIM_GET_COUNTER(encoder_left);
    uint16_t right = (uint16_t)__HAL_TIM_GET_COUNTER(encoder_right);
    /* Take differences modulo the associated hardware counter width. */
    uint32_t left_diff = left - previous_left;
    uint16_t right_diff = (uint16_t)(right - previous_right);
    bench.left_count += (left_diff <= INT32_MAX)
                        ? (int64_t)left_diff : (int64_t)left_diff - INT64_C(4294967296);
    bench.right_count += Signed16(right_diff);
    previous_left = left;
    previous_right = right;

    if (bench.imu_status == IMU_READY)
    {
        ImuSample(now);
    }
    else if (recovery_pending && (int32_t)(now - recovery_at_ms) >= 0)
    {
        bench.imu_status = ImuStart();
        recovery_pending = bench.imu_status != IMU_READY;
        recovery_at_ms = HAL_GetTick() + RECOVERY_RETRY_MS;
        previous_sample_ms = HAL_GetTick();
    }
}
