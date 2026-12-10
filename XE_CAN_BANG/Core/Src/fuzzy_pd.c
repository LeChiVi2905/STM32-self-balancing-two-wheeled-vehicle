#include "fuzzy_pd.h"

#include <stdint.h>

enum { MF_COUNT = 5, CENTROID_STEPS = 100 };

/* Rows: normalized position or angle error. Columns: measured rate.
 * Entries index NB, NS, ZE, PS, PB in the two revised Mamdani FIS files.
 */
static const uint8_t position_rules[MF_COUNT][MF_COUNT] = {
    {2, 1, 0, 0, 0},
    {3, 2, 1, 0, 0},
    {4, 4, 2, 0, 0},
    {4, 4, 3, 2, 1},
    {4, 4, 4, 3, 2}
};

static const uint8_t balance_rules[MF_COUNT][MF_COUNT] = {
    {3, 4, 4, 4, 4},
    {2, 3, 4, 4, 4},
    {0, 1, 2, 3, 4},
    {0, 0, 0, 1, 2},
    {0, 0, 0, 0, 1}
};

static float Min(float a, float b) { return a < b ? a : b; }
static float Max(float a, float b) { return a > b ? a : b; }

static void Membership(float x, float m[MF_COUNT])
{
    m[0] = Max(0.0f, Min(1.0f, -4.0f * x - 2.0f));
    m[1] = Max(0.0f, Min(2.0f * (x + 1.0f), -2.0f * x));
    m[2] = Max(0.0f, 1.0f - 2.0f * Max(x, -x));
    m[3] = Max(0.0f, Min(2.0f * x, 2.0f * (1.0f - x)));
    m[4] = Max(0.0f, Min(1.0f, 4.0f * x - 2.0f));
}

static float Evaluate(const uint8_t rules[MF_COUNT][MF_COUNT], float error, float rate)
{
    float error_mf[MF_COUNT];
    float rate_mf[MF_COUNT];
    float height[MF_COUNT] = {0};
    Membership(Max(-1.0f, Min(1.0f, error)), error_mf);
    Membership(Max(-1.0f, Min(1.0f, rate)), rate_mf);

    for (unsigned row = 0; row < MF_COUNT; ++row)
    {
        for (unsigned col = 0; col < MF_COUNT; ++col)
        {
            const unsigned output = rules[row][col];
            height[output] = Max(height[output], Min(error_mf[row], rate_mf[col]));
        }
    }

    float area = 0.0f;
    float moment = 0.0f;
    for (int i = -CENTROID_STEPS / 2; i <= CENTROID_STEPS / 2; ++i)
    {
        const float x = (float)i * (2.0f / CENTROID_STEPS);
        float output_mf[MF_COUNT];
        Membership(x, output_mf);
        float aggregate = 0.0f;
        for (unsigned term = 0; term < MF_COUNT; ++term)
        {
            aggregate = Max(aggregate, Min(height[term], output_mf[term]));
        }
        area += aggregate;
        moment += x * aggregate;
    }
    return area > 0.0f ? moment / area : 0.0f;
}

float FuzzyPd_Position(float error, float velocity)
{
    return Evaluate(position_rules, error, velocity);
}

float FuzzyPd_Balance(float error, float angular_velocity)
{
    return Evaluate(balance_rules, error, angular_velocity);
}

float FuzzyPd_Smooth(float previous, float requested, float dt, float time_constant)
{
    return previous + (dt / (time_constant + dt)) * (requested - previous);
}
