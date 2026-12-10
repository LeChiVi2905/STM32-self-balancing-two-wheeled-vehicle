#ifndef ROBOT_CONFIG_H
#define ROBOT_CONFIG_H

/* Replace the zeros with measurements before using 'arm'.
 * Axis numbers: 0 = X, 1 = Y, 2 = Z. Signs must be +1 or -1.
 * Positive pitch means the top of the robot leans in the forward direction.
 */
#define ROBOT_FORWARD_AXIS              1
#define ROBOT_UP_AXIS                   2
#define ROBOT_PITCH_GYRO_AXIS           0
#define ROBOT_FORWARD_ACCEL_SIGN       -1
#define ROBOT_UP_ACCEL_SIGN             1
#define ROBOT_PITCH_GYRO_SIGN           1
/* Raw accelerometer pitch measured with the chassis at mechanical zero. */
#define ROBOT_UPRIGHT_RAW_PITCH_RAD    -0.02995f
/* Desired chassis pitch, positive toward the front. */
#define ROBOT_BALANCE_PITCH_RAD        -0.016f

#define ROBOT_LEFT_RADIUS_M             0.0325f
#define ROBOT_RIGHT_RADIUS_M            0.0325f
#define ROBOT_LEFT_COUNTS_PER_REV       1300
#define ROBOT_RIGHT_COUNTS_PER_REV      1300
#define ROBOT_LEFT_ENCODER_SIGN        1
#define ROBOT_RIGHT_ENCODER_SIGN        -1
#define ROBOT_LEFT_MOTOR_SIGN          1
#define ROBOT_RIGHT_MOTOR_SIGN          -1
/* Motors: JGB37-520, 12 V, 333 rpm no-load (gear about 1:30, matches 1300 counts/rev). */
#define ROBOT_BUS_V                     12.0f

/* Simulink gains are starting values. Tune on the assembled robot. */
#define ROBOT_POSITION_ERROR_GAIN       8.0f
#define ROBOT_POSITION_RATE_GAIN        6.0f
#define ROBOT_POSITION_OUTPUT_GAIN      0.060f
#define ROBOT_ANGLE_ERROR_GAIN          8.0f
#define ROBOT_ANGLE_RATE_GAIN           0.6f
#define ROBOT_ANGLE_OUTPUT_GAIN         12.0f

/* Time constants in seconds for the sampled fuzzy controller. */
#define ROBOT_PITCH_REFERENCE_TAU_S     0.020f
#define ROBOT_ANGLE_RATE_TAU_S          0.010f
#define ROBOT_DUTY_TAU_S                0.010f

#define ROBOT_MAX_PITCH_REFERENCE_RAD   0.087f
#define ROBOT_MAX_DUTY                  0.65f
/* Smallest duty that starts the wheels turning (fraction). 0 disables
 * compensation. Measure with 'jog' and try live with the 'tune' command. */
#define ROBOT_DEADBAND_DUTY             0.0f
/* Duty per m/s of wheel speed that cancels motor back-EMF:
 * N*Kb/(R*V) = 30*0.01147/(0.0325*12) = 0.88. 0 disables it. */
#define ROBOT_BACK_EMF_DUTY_PER_MPS     0.88f
/* 1: power on, hold the robot upright and still 1.5 s -> it calibrates and
 * arms by itself, and again after a fall. 'disarm' or 'jog' turn it off. */
#define ROBOT_AUTO_START                1
#define ROBOT_REFERENCE_SPEED_MPS       0.20f
#define ROBOT_REFERENCE_ACCEL_MPS2      0.50f
#define ROBOT_ARM_PITCH_RAD             0.087f
#define ROBOT_FALL_PITCH_RAD            0.35f

#endif
