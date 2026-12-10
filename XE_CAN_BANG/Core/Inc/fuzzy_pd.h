#ifndef FUZZY_PD_H
#define FUZZY_PD_H

float FuzzyPd_Position(float error, float velocity);
float FuzzyPd_Balance(float error, float angular_velocity);
float FuzzyPd_Smooth(float previous, float requested, float dt, float time_constant);

#endif
