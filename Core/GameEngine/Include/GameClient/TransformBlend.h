#pragma once

namespace TransformBlend
{
void linear(const float previous[12], const float current[12], float phase, float out[12]);
void catmullRom(const float earlier[12], const float previous[12], const float current[12], float phase, float out[12]);
float angle(float previous, float current, float phase);
}
