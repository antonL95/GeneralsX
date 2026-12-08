#include "GameClient/TransformBlend.h"

#include <cmath>
#include <cstring>

namespace
{
constexpr float Pi = 3.14159265358979f;
constexpr float TwoPi = 2.0f * Pi;

struct Quat
{
	float w;
	float x;
	float y;
	float z;
};

bool sameRotation(const float a[12], const float b[12])
{
	for (int row = 0; row < 3; ++row)
		if (std::memcmp(a + row * 4, b + row * 4, 3 * sizeof(float)) != 0)
			return false;
	return true;
}

float uniformScale(const float m[12])
{
	return std::sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
}

Quat toQuat(const float m[12], float scale)
{
	const float inverse = scale > 0.0f ? 1.0f / scale : 1.0f;
	const float m00 = m[0] * inverse, m01 = m[1] * inverse, m02 = m[2] * inverse;
	const float m10 = m[4] * inverse, m11 = m[5] * inverse, m12 = m[6] * inverse;
	const float m20 = m[8] * inverse, m21 = m[9] * inverse, m22 = m[10] * inverse;
	const float trace = m00 + m11 + m22;
	Quat q;
	if (trace > 0.0f)
	{
		const float s = std::sqrt(trace + 1.0f) * 2.0f;
		q = {0.25f * s, (m21 - m12) / s, (m02 - m20) / s, (m10 - m01) / s};
	}
	else if (m00 > m11 && m00 > m22)
	{
		const float s = std::sqrt(1.0f + m00 - m11 - m22) * 2.0f;
		q = {(m21 - m12) / s, 0.25f * s, (m01 + m10) / s, (m02 + m20) / s};
	}
	else if (m11 > m22)
	{
		const float s = std::sqrt(1.0f + m11 - m00 - m22) * 2.0f;
		q = {(m02 - m20) / s, (m01 + m10) / s, 0.25f * s, (m12 + m21) / s};
	}
	else
	{
		const float s = std::sqrt(1.0f + m22 - m00 - m11) * 2.0f;
		q = {(m10 - m01) / s, (m02 + m20) / s, (m12 + m21) / s, 0.25f * s};
	}
	return q;
}

Quat slerp(const Quat& a, Quat b, float t)
{
	float dot = a.w * b.w + a.x * b.x + a.y * b.y + a.z * b.z;
	if (dot < 0.0f)
	{
		b = {-b.w, -b.x, -b.y, -b.z};
		dot = -dot;
	}
	float wa;
	float wb;
	if (dot > 0.9995f)
	{
		wa = 1.0f - t;
		wb = t;
	}
	else
	{
		const float theta = std::acos(dot);
		const float sinTheta = std::sin(theta);
		wa = std::sin((1.0f - t) * theta) / sinTheta;
		wb = std::sin(t * theta) / sinTheta;
	}
	Quat q = {wa * a.w + wb * b.w, wa * a.x + wb * b.x, wa * a.y + wb * b.y, wa * a.z + wb * b.z};
	const float length = std::sqrt(q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z);
	q = {q.w / length, q.x / length, q.y / length, q.z / length};
	return q;
}

void writeRotation(const Quat& q, float scale, float out[12])
{
	const float xx = q.x * q.x, yy = q.y * q.y, zz = q.z * q.z;
	const float xy = q.x * q.y, xz = q.x * q.z, yz = q.y * q.z;
	const float wx = q.w * q.x, wy = q.w * q.y, wz = q.w * q.z;
	out[0] = (1.0f - 2.0f * (yy + zz)) * scale;
	out[1] = 2.0f * (xy - wz) * scale;
	out[2] = 2.0f * (xz + wy) * scale;
	out[4] = 2.0f * (xy + wz) * scale;
	out[5] = (1.0f - 2.0f * (xx + zz)) * scale;
	out[6] = 2.0f * (yz - wx) * scale;
	out[8] = 2.0f * (xz - wy) * scale;
	out[9] = 2.0f * (yz + wx) * scale;
	out[10] = (1.0f - 2.0f * (xx + yy)) * scale;
}

void blendRotation(const float previous[12], const float current[12], float phase, float out[12])
{
	if (sameRotation(previous, current))
	{
		for (int row = 0; row < 3; ++row)
			std::memcpy(out + row * 4, current + row * 4, 3 * sizeof(float));
		return;
	}
	const float previousScale = uniformScale(previous);
	const float currentScale = uniformScale(current);
	const Quat q = slerp(toQuat(previous, previousScale), toQuat(current, currentScale), phase);
	writeRotation(q, previousScale + (currentScale - previousScale) * phase, out);
}

bool copiedAtEnds(const float previous[12], const float current[12], float phase, float out[12])
{
	if (phase <= 0.0f)
	{
		std::memcpy(out, previous, 12 * sizeof(float));
		return true;
	}
	if (phase >= 1.0f)
	{
		std::memcpy(out, current, 12 * sizeof(float));
		return true;
	}
	return false;
}
}

namespace TransformBlend
{
void linear(const float previous[12], const float current[12], float phase, float out[12])
{
	if (copiedAtEnds(previous, current, phase, out))
		return;
	blendRotation(previous, current, phase, out);
	for (int axis = 0; axis < 3; ++axis)
	{
		const int index = axis * 4 + 3;
		out[index] = previous[index] + (current[index] - previous[index]) * phase;
	}
}

void catmullRom(const float earlier[12], const float previous[12], const float current[12], float phase, float out[12])
{
	if (copiedAtEnds(previous, current, phase, out))
		return;
	blendRotation(previous, current, phase, out);
	const float t = phase;
	const float t2 = t * t;
	const float t3 = t2 * t;
	for (int axis = 0; axis < 3; ++axis)
	{
		const int index = axis * 4 + 3;
		const float p0 = earlier[index];
		const float p1 = previous[index];
		const float p2 = current[index];
		const float p3 = 2.0f * p2 - p1;
		out[index] = 0.5f * (2.0f * p1 + (p2 - p0) * t +
			(2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
			(3.0f * p1 - p0 - 3.0f * p2 + p3) * t3);
	}
}

float angle(float previous, float current, float phase)
{
	if (phase <= 0.0f)
		return previous;
	if (phase >= 1.0f)
		return current;
	float difference = std::fmod(current - previous, TwoPi);
	if (difference > Pi)
		difference -= TwoPi;
	else if (difference <= -Pi)
		difference += TwoPi;
	return previous + difference * phase;
}
}
