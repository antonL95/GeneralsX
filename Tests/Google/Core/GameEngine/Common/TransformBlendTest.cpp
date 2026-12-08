#include <gtest/gtest.h>

#include <cmath>
#include <cstring>

#include "GameClient/TransformBlend.h"

namespace
{
void makeTransform(float yaw, float scale, float x, float out[12])
{
	const float c = std::cos(yaw) * scale;
	const float s = std::sin(yaw) * scale;
	const float values[12] = {
		c, -s, 0.0f, x,
		s, c, 0.0f, 0.0f,
		0.0f, 0.0f, scale, 0.0f,
	};
	std::memcpy(out, values, sizeof(values));
}

float rowLength(const float m[12], int row)
{
	return std::sqrt(m[row * 4] * m[row * 4] + m[row * 4 + 1] * m[row * 4 + 1] + m[row * 4 + 2] * m[row * 4 + 2]);
}

constexpr float Pi = 3.14159265358979f;

TEST(TransformBlendTest, PhaseZeroIsPreviousBits)
{
	float earlier[12], previous[12], current[12], out[12];
	makeTransform(0.0f, 1.0f, -10.0f, earlier);
	makeTransform(0.0f, 1.0f, 0.0f, previous);
	makeTransform(1.0f, 1.0f, 10.0f, current);
	TransformBlend::linear(previous, current, 0.0f, out);
	EXPECT_EQ(std::memcmp(out, previous, sizeof(out)), 0);
	TransformBlend::catmullRom(earlier, previous, current, 0.0f, out);
	EXPECT_EQ(std::memcmp(out, previous, sizeof(out)), 0);
}

TEST(TransformBlendTest, PhaseOneIsCurrentBits)
{
	float earlier[12], previous[12], current[12], out[12];
	makeTransform(0.0f, 1.0f, -10.0f, earlier);
	makeTransform(0.0f, 1.0f, 0.0f, previous);
	makeTransform(1.0f, 1.0f, 10.0f, current);
	TransformBlend::linear(previous, current, 1.0f, out);
	EXPECT_EQ(std::memcmp(out, current, sizeof(out)), 0);
	TransformBlend::catmullRom(earlier, previous, current, 1.0f, out);
	EXPECT_EQ(std::memcmp(out, current, sizeof(out)), 0);
}

TEST(TransformBlendTest, HalfwayTranslation)
{
	float previous[12], current[12], out[12];
	makeTransform(0.0f, 1.0f, 0.0f, previous);
	makeTransform(0.0f, 1.0f, 10.0f, current);
	TransformBlend::linear(previous, current, 0.5f, out);
	EXPECT_EQ(out[3], 5.0f);
}

TEST(TransformBlendTest, SameRotationKeepsCurrentRotation)
{
	float previous[12], current[12], out[12];
	makeTransform(0.7f, 1.0f, 0.0f, previous);
	makeTransform(0.7f, 1.0f, 10.0f, current);
	TransformBlend::linear(previous, current, 0.3f, out);
	for (int row = 0; row < 3; ++row)
		EXPECT_EQ(std::memcmp(out + row * 4, current + row * 4, 3 * sizeof(float)), 0);
}

TEST(TransformBlendTest, RotationHalfway)
{
	float previous[12], current[12], out[12];
	makeTransform(0.0f, 1.0f, 0.0f, previous);
	makeTransform(Pi / 2.0f, 1.0f, 0.0f, current);
	TransformBlend::linear(previous, current, 0.5f, out);
	EXPECT_NEAR(out[0], 0.70710678f, 1e-5f);
	EXPECT_NEAR(out[4], 0.70710678f, 1e-5f);
}

TEST(TransformBlendTest, ShortestPath)
{
	float previous[12], current[12], out[12];
	makeTransform(170.0f * Pi / 180.0f, 1.0f, 0.0f, previous);
	makeTransform(-170.0f * Pi / 180.0f, 1.0f, 0.0f, current);
	TransformBlend::linear(previous, current, 0.5f, out);
	EXPECT_NEAR(out[0], -1.0f, 1e-5f);
}

TEST(TransformBlendTest, ScaleIsKeptWhileRotating)
{
	for (const float scale : {0.5f, 2.0f})
	{
		float previous[12], current[12], out[12];
		makeTransform(0.0f, scale, 0.0f, previous);
		makeTransform(1.0f, scale, 0.0f, current);
		TransformBlend::linear(previous, current, 0.5f, out);
		for (int row = 0; row < 3; ++row)
			EXPECT_NEAR(rowLength(out, row), scale, 1e-5f);
	}
}

TEST(TransformBlendTest, ScaleChangeBlends)
{
	float previous[12], current[12], out[12];
	makeTransform(0.4f, 1.0f, 0.0f, previous);
	makeTransform(0.4f, 2.0f, 0.0f, current);
	TransformBlend::linear(previous, current, 0.5f, out);
	EXPECT_NEAR(rowLength(out, 2), 1.5f, 1e-5f);
}

TEST(TransformBlendTest, CatmullRomStraightLineIsLinear)
{
	float earlier[12], previous[12], current[12], out[12];
	makeTransform(0.0f, 1.0f, 0.0f, earlier);
	makeTransform(0.0f, 1.0f, 10.0f, previous);
	makeTransform(0.0f, 1.0f, 20.0f, current);
	TransformBlend::catmullRom(earlier, previous, current, 0.5f, out);
	EXPECT_EQ(out[3], 15.0f);
}

TEST(TransformBlendTest, AngleWrapsShortWay)
{
	EXPECT_NEAR(std::fabs(TransformBlend::angle(3.0f, -3.0f, 0.5f)), 3.14159265f, 1e-5f);
	EXPECT_EQ(TransformBlend::angle(1.0f, 2.0f, 0.0f), 1.0f);
	EXPECT_EQ(TransformBlend::angle(1.0f, 2.0f, 1.0f), 2.0f);
}
}
