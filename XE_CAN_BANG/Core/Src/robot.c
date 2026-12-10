#include "robot.h"

#include "bringup.h"
#include "fuzzy_pd.h"
#include "robot_config.h"
#include "usb_console.h"

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RAD_PER_DEG 0.01745329252f
#define TWO_PI 6.28318530718f
#define MAX_SAMPLE_GAP_MS 12U
#define POSITION_PERIOD_MS 20U
#define CALIBRATION_SAMPLES 200U
#define JOG_SHORT_DURATION_MS 150U
#define JOG_SHORT_MAX_PERMILLE 150L
#define JOG_MAX_PERMILLE 300L
#define JOG_MAX_SECONDS 10L

typedef enum { IDLE, CALIBRATING, ARMED, JOGGING, FAULT } RobotMode;

static TIM_TypeDef *motor_timer;
static RobotMode mode;
static const char *fault_reason = "none";
static bool calibrated;
static bool position_control_active;
static float bus_volts;
static uint32_t last_sample;
static uint32_t last_sample_ms;
static uint32_t last_transfer_errors;
static uint32_t last_position_ms;
static uint32_t jog_started_ms;
static uint32_t jog_duration_ms;
static int64_t previous_left;
static int64_t previous_right;
static float left_m_per_count;
static float right_m_per_count;
static float gyro_bias;
static float pitch;
static float position;
static float velocity;
static float target;
static float reference;
static float reference_velocity;
static float pitch_reference_command;
static float pitch_reference;
static float control_angular_velocity;
static float duty;
static unsigned calibration_count;
static float calibration_gyro;
static float calibration_pitch;

/* Runtime-tunable balance loop values; start from robot_config.h. */
static float angle_error_gain = ROBOT_ANGLE_ERROR_GAIN;
static float angle_rate_gain = ROBOT_ANGLE_RATE_GAIN;
static float max_duty = ROBOT_MAX_DUTY;
/* Runtime-tunable position loop (ptune). */
static float pos_error_gain = ROBOT_POSITION_ERROR_GAIN;
static float pos_rate_gain = ROBOT_POSITION_RATE_GAIN;
static float pos_output_gain = ROBOT_POSITION_OUTPUT_GAIN;
/* Position hold switches on by itself this long after 'arm'. */
#define AUTO_HOLD_MS 0U /* hold position from the first sample after arm */
static float deadband_duty = ROBOT_DEADBAND_DUTY;
static float balance_pitch = ROBOT_BALANCE_PITCH_RAD;

/* Manual driving ('drive <mm/s> <turn pm>'), sent repeatedly by the GUI while a
 * button is held. Forward/back moves the position reference at drive_speed; the
 * fuzzy loops are unchanged. Turning adds +/- turn_duty to the two wheels
 * (open loop), so the mean duty that balances the robot is not changed. */
#define DRIVE_TIMEOUT_MS 300U   /* no repeat within this time -> brake and hold */
#define DRIVE_MAX_TURN 0.15f
#define DRIVE_MAX_LEAD_M 0.08f  /* reference stays at most this far ahead of x */
static bool drive_active;
static float drive_speed;       /* m/s, positive = forward */
static float turn_duty;         /* fraction, positive = turn left */
static uint32_t last_drive_ms;

/* Stand-alone start: hold the robot upright and still -> cal -> arm by itself.
 * 'disarm' and 'jog' turn it off; 'auto on' turns it back on. */
static bool auto_start = ROBOT_AUTO_START != 0;
static unsigned still_samples;
static bool auto_calibration; /* this cal was started by auto start */
#define AUTO_START_SAMPLES 300U /* 1.5 s at 5 ms per sample */
static bool ImuFresh(uint32_t now);


/* Snapshot of the last trip while armed, and peak duty since arm. */
static uint32_t armed_ms;
static float peak_duty;
/* Samples in a row with the accelerometer outside the upright window. */
static unsigned accel_fault_samples;
#define ACCEL_FAULT_SAMPLES 20U /* 100 ms at 5 ms per sample */
static bool trip_valid;
static const char *trip_reason = "none";
static uint32_t trip_after_ms;
static float trip_pitch;
static float trip_reference;
static float trip_rate;
static float trip_duty;
static float trip_peak_duty;
static float trip_position;
static float trip_velocity;

#define LOG_PERIOD_MS 20U
static bool log_enabled;
static bool tx_is_log;
static uint32_t last_log_ms;

static char rx_line[48];
static size_t rx_length;
static bool rx_invalid;
static uint32_t console_session;
static char tx_line[256];

static float Clamp(float value, float limit)
{
    return fmaxf(-limit, fminf(limit, value));
}

static bool ValidSign(int sign)
{
    return sign == 1 || sign == -1;
}

static bool ValidGeometry(void)
{
    return ROBOT_LEFT_RADIUS_M > 0.0f && ROBOT_RIGHT_RADIUS_M > 0.0f &&
           ROBOT_LEFT_COUNTS_PER_REV > 0 && ROBOT_RIGHT_COUNTS_PER_REV > 0 &&
           ValidSign(ROBOT_LEFT_ENCODER_SIGN) && ValidSign(ROBOT_RIGHT_ENCODER_SIGN);
}

static bool ValidOrientation(void)
{
    return ROBOT_FORWARD_AXIS >= 0 && ROBOT_FORWARD_AXIS <= 2 &&
           ROBOT_UP_AXIS >= 0 && ROBOT_UP_AXIS <= 2 &&
           ROBOT_PITCH_GYRO_AXIS >= 0 && ROBOT_PITCH_GYRO_AXIS <= 2 &&
           ROBOT_FORWARD_AXIS != ROBOT_UP_AXIS &&
           ROBOT_FORWARD_AXIS != ROBOT_PITCH_GYRO_AXIS &&
           ROBOT_UP_AXIS != ROBOT_PITCH_GYRO_AXIS &&
           ValidSign(ROBOT_FORWARD_ACCEL_SIGN) && ValidSign(ROBOT_UP_ACCEL_SIGN) &&
           ValidSign(ROBOT_PITCH_GYRO_SIGN);
}

static bool ValidConfig(void)
{
    return ValidGeometry() && ValidOrientation() &&
           ValidSign(ROBOT_LEFT_MOTOR_SIGN) && ValidSign(ROBOT_RIGHT_MOTOR_SIGN) &&
           ROBOT_BUS_V >= 6.5f && ROBOT_BUS_V <= 12.6f &&
           max_duty > 0.0f && max_duty <= 0.8f &&
           deadband_duty >= 0.0f && deadband_duty <= 0.2f &&
           ROBOT_REFERENCE_SPEED_MPS > 0.0f && ROBOT_REFERENCE_ACCEL_MPS2 > 0.0f &&
           ROBOT_ARM_PITCH_RAD > 0.0f &&
           fabsf(balance_pitch) +
               fmaxf(ROBOT_ARM_PITCH_RAD, ROBOT_MAX_PITCH_REFERENCE_RAD) < ROBOT_FALL_PITCH_RAD;
}

static void SetMotors(float left, float right)
{
    const uint32_t full = motor_timer->ARR + 1U;
    const uint32_t left_on = (uint32_t)(fabsf(left) * (float)full + 0.5f);
    const uint32_t right_on = (uint32_t)(fabsf(right) * (float)full + 0.5f);
    /* Drive/brake. During drive, IN1 IN2 = 10/01. During brake, both are high.
       A zero command sets both inputs low. Write all preload registers together. */
    motor_timer->CR1 |= TIM_CR1_UDIS;
    motor_timer->CCR1 = left_on == 0U ? 0U : (left > 0.0f ? full : full - left_on);
    motor_timer->CCR2 = left_on == 0U ? 0U : (left < 0.0f ? full : full - left_on);
    motor_timer->CCR3 = right_on == 0U ? 0U : (right > 0.0f ? full : full - right_on);
    motor_timer->CCR4 = right_on == 0U ? 0U : (right < 0.0f ? full : full - right_on);
    motor_timer->CR1 &= ~TIM_CR1_UDIS;
    if (left_on == 0U && right_on == 0U)
    {
        motor_timer->EGR = TIM_EGR_UG;
    }
}

static void Disarm(void)
{
    SetMotors(0.0f, 0.0f);
    duty = 0.0f;
    position_control_active = false;
    drive_active = false;
    drive_speed = turn_duty = 0.0f;
    mode = IDLE;
    fault_reason = "none";
}

static void Trip(const char *reason)
{
    if (mode == ARMED)
    {
        trip_valid = true;
        trip_reason = reason;
        trip_after_ms = HAL_GetTick() - armed_ms;
        trip_pitch = pitch;
        trip_reference = pitch_reference;
        trip_rate = control_angular_velocity;
        trip_duty = duty;
        trip_peak_duty = peak_duty;
        trip_position = position;
        trip_velocity = velocity;
    }
    Disarm();
    calibrated = false;
    mode = FAULT;
    fault_reason = reason;
}

/* End manual driving: stop the reference over the braking distance so the
   robot slows down smoothly, then holds that place. */
static void DriveRelease(void)
{
    if (drive_active && drive_speed != 0.0f)
    {
        target = reference + copysignf(reference_velocity * reference_velocity /
                                           (2.0f * ROBOT_REFERENCE_ACCEL_MPS2),
                                       reference_velocity);
    }
    drive_active = false;
    drive_speed = 0.0f;
    turn_duty = 0.0f;
}

static void UpdatePositionReference(float dt)
{
    if (drive_active && drive_speed != 0.0f)
    {
        /* Driving: the reference moves at the requested speed (ramped). */
        reference_velocity += Clamp(drive_speed - reference_velocity,
                                    ROBOT_REFERENCE_ACCEL_MPS2 * dt);
        reference += reference_velocity * dt;
        /* Do not let the reference run away from a robot that cannot keep up:
           otherwise it keeps a large gap that it must still cover after the
           button is released. */
        if (fabsf(reference - position) > DRIVE_MAX_LEAD_M)
        {
            reference = position + copysignf(DRIVE_MAX_LEAD_M, reference - position);
            reference_velocity = Clamp(reference_velocity, fabsf(velocity) + 0.05f);
        }
        target = reference;
        pitch_reference_command = balance_pitch + Clamp(
            pos_output_gain * FuzzyPd_Position(
                pos_error_gain * (reference - position),
                pos_rate_gain * velocity),
            ROBOT_MAX_PITCH_REFERENCE_RAD);
        return;
    }
    const float remaining = target - reference;
    const float braking_speed = sqrtf(2.0f * ROBOT_REFERENCE_ACCEL_MPS2 * fabsf(remaining));
    const float wanted = copysignf(fminf(braking_speed, ROBOT_REFERENCE_SPEED_MPS), remaining);
    reference_velocity += Clamp(wanted - reference_velocity, ROBOT_REFERENCE_ACCEL_MPS2 * dt);
    const float step = reference_velocity * dt;
    if ((remaining >= 0.0f && step >= remaining) || (remaining <= 0.0f && step <= remaining))
    {
        reference = target;
        reference_velocity = 0.0f;
    }
    else
    {
        reference += step;
    }

    pitch_reference_command = balance_pitch + Clamp(
        pos_output_gain * FuzzyPd_Position(
            pos_error_gain * (reference - position),
            pos_rate_gain * velocity),
        ROBOT_MAX_PITCH_REFERENCE_RAD);
}

static bool StartCalibration(void)
{
    if (mode != IDLE || !ValidOrientation() || !ImuFresh(HAL_GetTick()))
    {
        return false;
    }
    calibrated = false;
    calibration_count = 0U;
    calibration_gyro = 0.0f;
    calibration_pitch = 0.0f;
    mode = CALIBRATING;
    return true;
}

static bool ArmNow(void)
{
    if (mode != IDLE || !ValidConfig() || !calibrated ||
        !ImuFresh(HAL_GetTick()) ||
        fabsf(pitch - balance_pitch) > ROBOT_ARM_PITCH_RAD ||
        ROBOT_UP_ACCEL_SIGN * bench.accel_g[ROBOT_UP_AXIS] < 0.8f ||
        fabsf(bench.accel_g[ROBOT_PITCH_GYRO_AXIS]) > 0.2f)
    {
        return false;
    }
    position = velocity = target = reference = reference_velocity = 0.0f;
    position_control_active = false;
    drive_active = false;
    drive_speed = turn_duty = 0.0f;
    pitch_reference = pitch_reference_command = balance_pitch;
    control_angular_velocity = 0.0f;
    duty = peak_duty = 0.0f;
    accel_fault_samples = 0U;
    armed_ms = HAL_GetTick();
    last_position_ms = last_sample_ms;
    mode = ARMED;
    return true;
}

/* Faults that a person fixes by standing the robot up again. */
static bool AutoRetryFault(void)
{
    return mode == FAULT &&
           (strncmp(fault_reason, "fallen", 6) == 0 ||
            strcmp(fault_reason, "hold_upright_and_still") == 0);
}

static void ProcessSample(void)
{
    const uint32_t sample_ms = bench.imu_last_sample_ms;
    const uint32_t interval = sample_ms - last_sample_ms;
    last_sample = bench.imu_samples;
    last_sample_ms = sample_ms;
    const float dt = (float)interval * 0.001f;

    const int64_t left = bench.left_count;
    const int64_t right = bench.right_count;
    const int64_t left_delta = left - previous_left;
    const int64_t right_delta = right - previous_right;
    previous_left = left;
    previous_right = right;

    if (interval == 0U || interval > MAX_SAMPLE_GAP_MS)
    {
        if (mode == ARMED || mode == CALIBRATING)
        {
            Trip("sample_gap");
        }
        calibrated = false;
        return;
    }
    if (!ValidOrientation())
    {
        return;
    }

    const float ax = bench.accel_g[0];
    const float ay = bench.accel_g[1];
    const float az = bench.accel_g[2];
    const float g_squared = ax * ax + ay * ay + az * az;
    const float up_g = ROBOT_UP_ACCEL_SIGN * bench.accel_g[ROBOT_UP_AXIS];
    const float side_g = bench.accel_g[ROBOT_PITCH_GYRO_AXIS];
    const float raw_pitch = atan2f(-ROBOT_FORWARD_ACCEL_SIGN * bench.accel_g[ROBOT_FORWARD_AXIS],
                                  up_g);
    const float acceleration_pitch = raw_pitch - ROBOT_UPRIGHT_RAW_PITCH_RAD;
    const float gyro = ROBOT_PITCH_GYRO_SIGN * bench.gyro_dps[ROBOT_PITCH_GYRO_AXIS] * RAD_PER_DEG;

    const bool still_upright =
        g_squared >= 0.81f && g_squared <= 1.21f && up_g >= 0.8f &&
        fabsf(side_g) <= 0.2f &&
        fabsf(acceleration_pitch - balance_pitch) <= ROBOT_ARM_PITCH_RAD &&
        fabsf(bench.gyro_dps[0]) <= 5.0f && fabsf(bench.gyro_dps[1]) <= 5.0f &&
        fabsf(bench.gyro_dps[2]) <= 5.0f && left_delta == 0 && right_delta == 0;

    if (auto_start && (mode == IDLE || AutoRetryFault()))
    {
        still_samples = still_upright ? still_samples + 1U : 0U;
        if (still_samples >= AUTO_START_SAMPLES)
        {
            still_samples = 0U;
            if (mode == FAULT)
            {
                Disarm();
            }
            auto_calibration = StartCalibration();
            return;
        }
    }
    else
    {
        still_samples = 0U;
    }

    if (mode == CALIBRATING)
    {
        if (!still_upright)
        {
            Trip("hold_upright_and_still");
            return;
        }
        calibration_gyro += gyro;
        calibration_pitch += acceleration_pitch;
        if (++calibration_count == CALIBRATION_SAMPLES)
        {
            gyro_bias = calibration_gyro / CALIBRATION_SAMPLES;
            pitch = calibration_pitch / CALIBRATION_SAMPLES;
            calibrated = true;
            mode = IDLE;
            if (auto_start && auto_calibration)
            {
                (void)ArmNow();
            }
        }
        return;
    }

    if (!calibrated)
    {
        return;
    }
    if (g_squared < 0.04f || fabsf(gyro) > 480.0f * RAD_PER_DEG)
    {
        Trip("imu_range");
        return;
    }
    const float angular_velocity = gyro - gyro_bias;
    pitch += angular_velocity * dt;
    if (g_squared >= 0.64f && g_squared <= 1.44f)
    {
        const float difference = acceleration_pitch - pitch;
        if (fabsf(difference) < 0.7f)
        {
            pitch += (dt / (0.35f + dt)) * difference;
        }
        else if (mode == IDLE)
        {
            pitch = acceleration_pitch;
        }
    }

    if (mode != ARMED)
    {
        return;
    }
    if (fabsf(pitch) >= ROBOT_FALL_PITCH_RAD)
    {
        Trip("fallen");
        return;
    }
    /* Vibration and bumps give short accelerometer spikes while balancing, so the
       accelerometer checks must hold for 100 ms before they count as a fall. */
    if (up_g < 0.25f || fabsf(side_g) > 0.7f)
    {
        if (++accel_fault_samples >= ACCEL_FAULT_SAMPLES)
        {
            Trip(up_g < 0.25f ? "fallen_up_g" : "fallen_side_g");
            return;
        }
    }
    else
    {
        accel_fault_samples = 0U;
    }

    const float dx = 0.5f * ((float)left_delta * left_m_per_count +
                             (float)right_delta * right_m_per_count);
    position += dx;
    velocity += (dt / (0.04f + dt)) * (dx / dt - velocity);

    const uint32_t position_interval = sample_ms - last_position_ms;
    if (!position_control_active && HAL_GetTick() - armed_ms >= AUTO_HOLD_MS)
    {
        /* Same as 'stop': hold the place reached after the robot settles. */
        target = reference = position;
        reference_velocity = 0.0f;
        last_position_ms = sample_ms;
        position_control_active = true;
    }
    if (position_control_active && position_interval >= POSITION_PERIOD_MS)
    {
        last_position_ms = sample_ms;
        UpdatePositionReference((float)position_interval * 0.001f);
    }

    pitch_reference = FuzzyPd_Smooth(pitch_reference, pitch_reference_command, dt,
                                    ROBOT_PITCH_REFERENCE_TAU_S);
    control_angular_velocity = FuzzyPd_Smooth(control_angular_velocity, angular_velocity, dt,
                                             ROBOT_ANGLE_RATE_TAU_S);
    const float voltage = ROBOT_ANGLE_OUTPUT_GAIN * FuzzyPd_Balance(
        angle_error_gain * (pitch_reference - pitch),
        angle_rate_gain * control_angular_velocity);
    /* Back-EMF feedforward: a moving wheel eats part of the voltage, so add
     * the duty that cancels it. Without it the angle loop needs a large pitch
     * error just to keep rolling and the position loop runs away. */
    const float requested_duty = Clamp(Clamp(voltage, 12.0f) / bus_volts +
                                       ROBOT_BACK_EMF_DUTY_PER_MPS * velocity, max_duty);
    duty = FuzzyPd_Smooth(duty, requested_duty, dt, ROBOT_DUTY_TAU_S);
    peak_duty = fmaxf(peak_duty, fabsf(duty));
    /* Deadband compensation: add the measured start-up duty, faded in over the
       first 2 % of command so the output does not jump when duty crosses zero. */
    const float magnitude = fabsf(duty);
    const float output = copysignf(deadband_duty * fminf(1.0f, magnitude / 0.02f) +
                                   (1.0f - deadband_duty) * magnitude, duty);
    /* Turn left: right wheel forward more, left wheel less. */
    const float left_out = Clamp(output - turn_duty, 0.8f);
    const float right_out = Clamp(output + turn_duty, 0.8f);
    SetMotors(left_out * ROBOT_LEFT_MOTOR_SIGN, right_out * ROBOT_RIGHT_MOTOR_SIGN);
}

static bool ImuFresh(uint32_t now)
{
    return bench.imu_status == IMU_READY && bench.imu_samples != 0U &&
           now - bench.imu_last_sample_ms <= MAX_SAMPLE_GAP_MS;
}

static bool ReadInteger(const char *text, long *value)
{
    char *end;
    *value = strtol(text, &end, 10);
    return end != text && *end == '\0';
}

static void Reply(const char *message)
{
    if (tx_line[0] == '\0')
    {
        snprintf(tx_line, sizeof(tx_line), "%s\r\n", message);
    }
}

static void StartJog(long left, long right, uint32_t duration_ms, bool use_motor_signs)
{
    if (mode != IDLE)
    {
        Reply("ERR jog requires idle");
        return;
    }

    const float left_duty = (float)left / 1000.0f;
    const float right_duty = (float)right / 1000.0f;
    duty = fabsf(left_duty) >= fabsf(right_duty) ? left_duty : right_duty;
    calibrated = false;
    auto_start = false; /* a robot on the stand must not arm by itself */
    jog_duration_ms = duration_ms;
    jog_started_ms = HAL_GetTick();
    mode = JOGGING;
    const int left_sign = use_motor_signs ? ROBOT_LEFT_MOTOR_SIGN : 1;
    const int right_sign = use_motor_signs ? ROBOT_RIGHT_MOTOR_SIGN : 1;
    SetMotors(left_duty * left_sign, right_duty * right_sign);

    if (tx_line[0] == '\0')
    {
        snprintf(tx_line, sizeof(tx_line), "OK jog %lu ms\r\n", (unsigned long)duration_ms);
    }
}

static void CommandJogPair(const char *args)
{
    char *left_end;
    const long left = strtol(args, &left_end, 10);
    if (left_end == args || *left_end != ' ')
    {
        Reply("ERR usage: jog <left pwm> <right pwm> <seconds>");
        return;
    }

    const char *right_start = left_end + 1;
    char *right_end;
    const long right = strtol(right_start, &right_end, 10);
    long seconds;
    if (right_end == right_start || *right_end != ' ' ||
        !ReadInteger(right_end + 1, &seconds))
    {
        Reply("ERR usage: jog <left pwm> <right pwm> <seconds>");
        return;
    }
    if (left < -JOG_MAX_PERMILLE || left > JOG_MAX_PERMILLE ||
        right < -JOG_MAX_PERMILLE || right > JOG_MAX_PERMILLE ||
        (left == 0L && right == 0L) || seconds < 1L || seconds > JOG_MAX_SECONDS)
    {
        Reply("ERR jog: PWM -300..300, at least one nonzero, time 1..10 s");
        return;
    }

    if ((left != 0L && !ValidSign(ROBOT_LEFT_MOTOR_SIGN)) ||
        (right != 0L && !ValidSign(ROBOT_RIGHT_MOTOR_SIGN)))
    {
        Reply("ERR jog requires motor signs; use jog l/r to test raw PWM");
        return;
    }

    StartJog(left, right, (uint32_t)seconds * 1000U, true);
}

static void ReplyStatus(void)
{
    if (tx_line[0] != '\0')
    {
        return;
    }
    static const char *const names[] = {"idle", "calibrating", "armed", "jogging", "fault"};
    snprintf(tx_line, sizeof(tx_line),
             "%s cfg=%u cal=%u fault=%s imu=%u id=%02X n=%lu err=%lu enc=%ld,%ld "
             "a_mg=%ld,%ld,%ld g_dps10=%ld,%ld,%ld pitch_mrad=%ld ref_mrad=%ld "
             "x_mm=%ld target_mm=%ld duty_pm=%ld auto=%u\r\n",
             names[mode], (unsigned)ValidConfig(), (unsigned)calibrated, fault_reason,
             (unsigned)bench.imu_status, (unsigned)bench.imu_who_am_i,
             (unsigned long)bench.imu_samples, (unsigned long)bench.imu_transfer_errors,
             (long)(int32_t)bench.left_count, (long)(int32_t)bench.right_count,
             (long)(bench.accel_g[0] * 1000.0f), (long)(bench.accel_g[1] * 1000.0f),
             (long)(bench.accel_g[2] * 1000.0f), (long)(bench.gyro_dps[0] * 10.0f),
             (long)(bench.gyro_dps[1] * 10.0f), (long)(bench.gyro_dps[2] * 10.0f),
             (long)(pitch * 1000.0f), (long)(pitch_reference * 1000.0f),
             (long)(position * 1000.0f), (long)(target * 1000.0f), (long)(duty * 1000.0f),
             (unsigned)auto_start);
}

static long Milli(float value)
{
    return (long)(value * 1000.0f + copysignf(0.5f, value));
}

static void ReplyTune(void)
{
    if (tx_line[0] == '\0')
    {
        snprintf(tx_line, sizeof(tx_line),
                 "tune err_gain_x1000=%ld rate_gain_x1000=%ld max_duty_pm=%ld deadband_pm=%ld\r\n",
                 Milli(angle_error_gain), Milli(angle_rate_gain), Milli(max_duty),
                 Milli(deadband_duty));
    }
}

static void CommandTune(const char *args)
{
    if (args == NULL)
    {
        ReplyTune();
        return;
    }
    if (mode == ARMED || mode == JOGGING || mode == CALIBRATING)
    {
        Reply("ERR tune requires idle or fault");
        return;
    }
    char *end;
    const float error_gain = strtof(args, &end);
    const char *next = end;
    const float rate_gain = strtof(next, &end);
    long duty_pm;
    long deadband_pm;
    const bool parsed = end != next && *end == ' ' &&
                        sscanf(end, " %ld %ld", &duty_pm, &deadband_pm) == 2;
    if (!parsed || !(error_gain > 0.0f && error_gain <= 30.0f) ||
        !(rate_gain > 0.0f && rate_gain <= 5.0f) ||
        duty_pm < 50L || duty_pm > 800L || deadband_pm < 0L || deadband_pm > 200L)
    {
        Reply("ERR tune <err gain 0..30> <rate gain 0..5> <max duty pm 50..800> <deadband pm 0..200>");
        return;
    }
    angle_error_gain = error_gain;
    angle_rate_gain = rate_gain;
    max_duty = (float)duty_pm / 1000.0f;
    deadband_duty = (float)deadband_pm / 1000.0f;
    ReplyTune();
}

static void ReplyPtune(void)
{
    if (tx_line[0] == '\0')
    {
        snprintf(tx_line, sizeof(tx_line),
                 "ptune err_gain_x1000=%ld rate_gain_x1000=%ld out_mrad=%ld hold=%u\r\n",
                 Milli(pos_error_gain), Milli(pos_rate_gain), Milli(pos_output_gain),
                 (unsigned)position_control_active);
    }
}

/* ptune [<err gain> <rate gain> <out mrad>]: position loop gains, allowed while armed. */
static void CommandPtune(const char *args)
{
    if (args == NULL)
    {
        ReplyPtune();
        return;
    }
    char *end;
    const float error_gain = strtof(args, &end);
    const char *next = end;
    const float rate_gain = strtof(next, &end);
    long out_mrad;
    const bool parsed = end != next && *end == ' ' && sscanf(end, " %ld", &out_mrad) == 1;
    if (!parsed || !(error_gain >= 0.0f && error_gain <= 20.0f) ||
        !(rate_gain >= 0.0f && rate_gain <= 20.0f) || out_mrad < 0L || out_mrad > 87L ||
        mode == CALIBRATING)
    {
        Reply("ERR ptune <err gain 0..20> <rate gain 0..20> <out mrad 0..87>");
        return;
    }
    pos_error_gain = error_gain;
    pos_rate_gain = rate_gain;
    pos_output_gain = 0.001f * (float)out_mrad;
    ReplyPtune();
}

static void ReplyTrip(void)
{
    if (tx_line[0] != '\0')
    {
        return;
    }
    if (!trip_valid)
    {
        Reply("trip none");
        return;
    }
    snprintf(tx_line, sizeof(tx_line),
             "trip %s after_ms=%lu pitch_mrad=%ld ref_mrad=%ld rate_mrads=%ld duty_pm=%ld "
             "peak_duty_pm=%ld max_duty_pm=%ld x_mm=%ld v_mmps=%ld\r\n",
             trip_reason, (unsigned long)trip_after_ms, Milli(trip_pitch), Milli(trip_reference),
             Milli(trip_rate), Milli(trip_duty), Milli(trip_peak_duty), Milli(max_duty),
             Milli(trip_position), Milli(trip_velocity));
}

/* trim [<mrad>]: show or set the balance pitch. Allowed while armed in steps of
   at most 20 mrad so the setpoint can be walked to the true balance point. */
static void CommandTrim(const char *args)
{
    long mrad;
    if (args != NULL)
    {
        const float wanted = 0.001f * (float)strtol(args, NULL, 10);
        if (!ReadInteger(args, &mrad) || mrad < -87L || mrad > 87L)
        {
            Reply("ERR trim <mrad -87..87>");
            return;
        }
        if (mode == CALIBRATING || (mode == ARMED && fabsf(wanted - balance_pitch) > 0.0205f))
        {
            Reply("ERR trim: not while calibrating; at most 20 mrad per step while armed");
            return;
        }
        balance_pitch = wanted;
        if (mode == ARMED && !position_control_active)
        {
            pitch_reference_command = balance_pitch;
        }
    }
    if (tx_line[0] == '\0')
    {
        snprintf(tx_line, sizeof(tx_line), "trim balance_mrad=%ld\r\n", Milli(balance_pitch));
    }
}

static void Command(const char *line)
{
    long amount;
    if (strcmp(line, "disarm") == 0)
    {
        Disarm();
        auto_start = false;
        Reply("OK disarmed; auto start off (send 'auto on' to re-enable)");
    }
    else if (strcmp(line, "auto on") == 0 || strcmp(line, "auto off") == 0)
    {
        auto_start = line[6] == 'n';
        still_samples = 0U;
        Reply(auto_start ? "OK auto start on: hold upright and still 1.5 s to cal+arm"
                         : "OK auto start off");
    }
    else if (strcmp(line, "stop") == 0)
    {
        if (mode == ARMED)
        {
            drive_active = false;
            drive_speed = turn_duty = 0.0f;
            target = position;
            reference = position;
            reference_velocity = 0.0f;
            last_position_ms = last_sample_ms;
            position_control_active = true;
            Reply("OK holding position");
        }
        else if (mode == JOGGING)
        {
            Disarm();
            Reply("OK disarmed");
        }
        else
        {
            Reply("ERR not armed");
        }
    }
    else if (strcmp(line, "home") == 0)
    {
        /* Go back to where the robot was armed (x = 0), even after move/stop or
           a push. The reference ramps there at the normal speed/acceleration. */
        if (mode != ARMED)
        {
            Reply("ERR not armed");
            return;
        }
        if (!position_control_active)
        {
            reference = position;
            reference_velocity = 0.0f;
            last_position_ms = last_sample_ms;
            position_control_active = true;
        }
        drive_active = false;
        drive_speed = turn_duty = 0.0f;
        target = 0.0f;
        Reply("OK home");
    }
    else if (strncmp(line, "drive ", 6) == 0)
    {
        long speed_mmps;
        long turn_pm;
        if (sscanf(line + 6, "%ld %ld", &speed_mmps, &turn_pm) != 2 ||
            speed_mmps < -1000L || speed_mmps > 1000L || turn_pm < -1000L || turn_pm > 1000L)
        {
            Reply("ERR drive <speed mm/s> <turn pm, + = left>");
            return;
        }
        if (mode != ARMED)
        {
            Reply("ERR not armed");
            return;
        }
        if (speed_mmps == 0L && turn_pm == 0L)
        {
            DriveRelease();
            return; /* silent: replies would crowd out the log lines */
        }
        if (!position_control_active)
        {
            reference = position;
            reference_velocity = 0.0f;
            last_position_ms = last_sample_ms;
            position_control_active = true;
        }
        const float speed = Clamp(0.001f * (float)speed_mmps, ROBOT_REFERENCE_SPEED_MPS);
        if (speed == 0.0f && drive_active && drive_speed != 0.0f)
        {
            DriveRelease(); /* switched from driving to turning in place */
        }
        else if (speed == 0.0f && !drive_active)
        {
            /* turning in place: keep holding the current place */
            target = reference;
        }
        drive_active = true;
        drive_speed = speed;
        turn_duty = Clamp(0.001f * (float)turn_pm, DRIVE_MAX_TURN);
        last_drive_ms = HAL_GetTick();
    }
    else if (strcmp(line, "cal") == 0)
    {
        auto_calibration = false;
        if (!StartCalibration())
        {
            Reply("ERR cal requires idle, configured axes/signs and a live IMU");
            return;
        }
        Reply("OK calibrating; hold near balance angle and still, then read status");
    }
    else if (strcmp(line, "arm") == 0)
    {
        if (!ArmNow())
        {
            Reply("ERR arm requires idle, valid config, cal=1 and near balance angle");
            return;
        }
        Reply("OK armed");
    }
    else if (strncmp(line, "move ", 5) == 0 && ReadInteger(line + 5, &amount) &&
             amount >= -1000L && amount <= 1000L)
    {
        if (mode != ARMED)
        {
            Reply("ERR not armed");
            return;
        }
        if (!position_control_active)
        {
            reference = position;
            reference_velocity = 0.0f;
            last_position_ms = last_sample_ms;
            position_control_active = true;
        }
        drive_active = false;
        drive_speed = turn_duty = 0.0f;
        target = position + (float)amount * 0.001f;
        Reply("OK move");
    }
    else if ((strncmp(line, "jog l ", 6) == 0 || strncmp(line, "jog r ", 6) == 0) &&
             ReadInteger(line + 6, &amount) && amount != 0L &&
             ((amount >= -JOG_SHORT_MAX_PERMILLE && amount <= JOG_SHORT_MAX_PERMILLE) ||
              amount == JOG_MAX_PERMILLE || amount == -JOG_MAX_PERMILLE))
    {
        const bool long_jog = amount == JOG_MAX_PERMILLE || amount == -JOG_MAX_PERMILLE;
        const uint32_t duration_ms = long_jog ? (uint32_t)JOG_MAX_SECONDS * 1000U : JOG_SHORT_DURATION_MS;
        StartJog(line[4] == 'l' ? amount : 0L, line[4] == 'r' ? amount : 0L, duration_ms, false);
    }
    else if (strncmp(line, "jog ", 4) == 0)
    {
        CommandJogPair(line + 4);
    }
    else if (strcmp(line, "status") == 0)
    {
        ReplyStatus();
    }
    else if (strcmp(line, "tune") == 0 || strncmp(line, "tune ", 5) == 0)
    {
        CommandTune(line[4] == ' ' ? line + 5 : NULL);
    }
    else if (strcmp(line, "trip") == 0)
    {
        ReplyTrip();
    }
    else if (strcmp(line, "ptune") == 0 || strncmp(line, "ptune ", 6) == 0)
    {
        CommandPtune(line[5] == ' ' ? line + 6 : NULL);
    }
    else if (strcmp(line, "trim") == 0 || strncmp(line, "trim ", 5) == 0)
    {
        CommandTrim(line[4] == ' ' ? line + 5 : NULL);
    }
    else if (strcmp(line, "log on") == 0 || strcmp(line, "log off") == 0)
    {
        log_enabled = line[5] == 'n';
        last_log_ms = HAL_GetTick();
        Reply(log_enabled ? "OK log on: L t_ms pitch_mrad ref_mrad rate_mrads duty_pm x_mm xref_mm armed" :
                            "OK log off");
    }
    else
    {
        Reply("Commands: status | cal | arm | move <signed mm> | stop | home | drive <mm/s> <turn pm> | disarm | jog <left pwm> <right pwm> <seconds> | "
              "tune [<err gain> <rate gain> <max duty pm> <deadband pm>] | ptune [<err> <rate> <out mrad>] | trip | trim [<mrad>] | log on|off | auto on|off");
    }
}

static void PollConsole(void)
{
    const uint32_t session = UsbConsole_Session();
    if (session != console_session)
    {
        console_session = session;
        rx_length = 0U;
        rx_invalid = false;
        tx_line[0] = '\0';
        tx_is_log = false;
    }
    /* Process a bounded number of bytes and at most one command per pass. */
    uint8_t byte;
    for (unsigned budget = 0; budget < 16U && UsbConsole_Read(&byte); ++budget)
    {
        if (UsbConsole_Session() != session)
        {
            return;
        }
        if (byte == '\r' || byte == '\n')
        {
            if (!rx_invalid && rx_length != 0U)
            {
                rx_line[rx_length] = '\0';
                if (tx_is_log)
                {
                    tx_line[0] = '\0'; /* A command reply replaces an unsent log line. */
                    tx_is_log = false;
                }
                Command(rx_line);
                rx_length = 0U;
                break;
            }
            if (rx_invalid)
            {
                Reply("ERR invalid input; retype command");
            }
            rx_length = 0U;
            rx_invalid = false;
        }
        else if (byte == '\b' || byte == 0x7FU)
        {
            if (rx_length > 0U)
            {
                --rx_length;
            }
        }
        else if (byte == 0x15U) /* Ctrl+U clears pending input. */
        {
            rx_length = 0U;
            rx_invalid = false;
        }
        else if (byte >= ' ' && byte <= '~' && rx_length < sizeof(rx_line) - 1U)
        {
            rx_line[rx_length++] = (char)byte;
        }
        else
        {
            rx_invalid = true;
        }
    }
    const uint32_t now = HAL_GetTick();
    if (tx_line[0] == '\0' && log_enabled && now - last_log_ms >= LOG_PERIOD_MS)
    {
        last_log_ms = now;
        snprintf(tx_line, sizeof(tx_line), "L %lu %ld %ld %ld %ld %ld %ld %u\r\n",
                 (unsigned long)now, Milli(pitch), Milli(pitch_reference),
                 Milli(control_angular_velocity), Milli(duty), Milli(position),
                 /* x reference the position loop follows (ramps to target), and armed flag */
                 Milli(position_control_active ? reference : position), (unsigned)(mode == ARMED));
        tx_is_log = true;
    }
    if (tx_line[0] != '\0' && UsbConsole_Write(tx_line))
    {
        tx_line[0] = '\0';
        tx_is_log = false;
    }
}

void Robot_Start(TIM_HandleTypeDef *pwm)
{
    motor_timer = pwm->Instance;
    bus_volts = ROBOT_BUS_V;
    const unsigned left_counts = ROBOT_LEFT_COUNTS_PER_REV;
    const unsigned right_counts = ROBOT_RIGHT_COUNTS_PER_REV;
    if (left_counts != 0U && right_counts != 0U)
    {
        left_m_per_count = TWO_PI * ROBOT_LEFT_RADIUS_M * ROBOT_LEFT_ENCODER_SIGN / (float)left_counts;
        right_m_per_count = TWO_PI * ROBOT_RIGHT_RADIUS_M * ROBOT_RIGHT_ENCODER_SIGN / (float)right_counts;
    }

    last_sample_ms = HAL_GetTick();

    /* Independent watchdog stops stale PWM if the main loop stalls. */
    IWDG->KR = 0xCCCCU;
    IWDG->KR = 0x5555U;
    IWDG->PR = 2U;
    IWDG->RLR = 199U;
    while (IWDG->SR != 0U) {}
    IWDG->KR = 0xAAAAU;
}

void Robot_Poll(void)
{
    const uint32_t now = HAL_GetTick();
    if (bench.imu_transfer_errors != last_transfer_errors)
    {
        last_transfer_errors = bench.imu_transfer_errors;
        if (mode == ARMED || mode == CALIBRATING)
        {
            Trip("imu_spi");
        }
        calibrated = false;
    }
    if (bench.imu_samples != last_sample)
    {
        ProcessSample();
    }
    if ((mode == ARMED || mode == CALIBRATING) && !ImuFresh(now))
    {
        Trip("imu_stale");
    }
    if (drive_active && now - last_drive_ms > DRIVE_TIMEOUT_MS)
    {
        DriveRelease(); /* button released or USB lost */
    }
    if (mode == JOGGING && now - jog_started_ms >= jog_duration_ms)
    {
        Disarm();
    }
    PollConsole();
    IWDG->KR = 0xAAAAU;
}
