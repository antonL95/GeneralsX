#include "FrameMath.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <vector>

namespace
{
using Render::FitRect;
using Render::Fit_Rect;
using Render::Gamma_Ramp;
using Render::GammaRampEntries;

void Expect_Rect(const FitRect &rect, int x, int y, int width, int height)
{
	EXPECT_EQ(rect.x, x);
	EXPECT_EQ(rect.y, y);
	EXPECT_EQ(rect.width, width);
	EXPECT_EQ(rect.height, height);
}

TEST(FitRect, AddsBarsLeftAndRightOnAWiderTarget)
{
	Expect_Rect(Fit_Rect(1024, 768, 1920, 1080), 240, 0, 1440, 1080);
	Expect_Rect(Fit_Rect(800, 600, 2560, 1600), 213, 0, 2133, 1600);
}

TEST(FitRect, AddsBarsAboveAndBelowOnATallerTarget)
{
	Expect_Rect(Fit_Rect(1920, 1080, 1024, 768), 0, 96, 1024, 576);
	Expect_Rect(Fit_Rect(1024, 768, 1024, 1000), 0, 116, 1024, 768);
}

TEST(FitRect, FillsATargetOfTheSameAspect)
{
	Expect_Rect(Fit_Rect(1024, 768, 2048, 1536), 0, 0, 2048, 1536);
	Expect_Rect(Fit_Rect(1280, 720, 1280, 720), 0, 0, 1280, 720);
}

std::vector<std::uint16_t> Ramp(float gamma, float bright, float contrast, bool useLimit)
{
	std::vector<std::uint16_t> ramp(3 * GammaRampEntries);
	Gamma_Ramp(gamma, bright, contrast, useLimit, ramp.data());
	return ramp;
}

TEST(GammaRamp, IsLinearAtNeutralSettings)
{
	const auto ramp = Ramp(1.0f, 0.0f, 1.0f, true);
	for (int i = 0; i < GammaRampEntries; ++i)
	{
		const auto expected = std::uint16_t(i / 256.0f * 65535);
		EXPECT_EQ(ramp[i], expected) << i;
		EXPECT_EQ(ramp[GammaRampEntries + i], expected) << i;
		EXPECT_EQ(ramp[GammaRampEntries * 2 + i], expected) << i;
	}
	EXPECT_EQ(ramp[128], 32767);
	EXPECT_EQ(ramp[255], 65279);
}

TEST(GammaRamp, AppliesGammaContrastBrightnessAndLimit)
{
	const auto ramp = Ramp(2.0f, 0.1f, 1.5f, true);
	EXPECT_EQ(ramp[0], std::uint16_t(0.1f * 65535));
	EXPECT_EQ(ramp[96], std::uint16_t(0.1f * 65535));
	const float x = std::sqrt(128 / 256.0f - 0.375f);
	EXPECT_EQ(ramp[128], std::uint16_t((1.5f * x + 0.1f) * 65535));
	EXPECT_EQ(ramp[200], 65535);
	const auto noLimit = Ramp(2.0f, 0.1f, 1.5f, false);
	EXPECT_GT(noLimit[96], ramp[96]);
}

TEST(GammaRamp, BoundsItsSettings)
{
	EXPECT_EQ(Ramp(10.0f, 0.0f, 1.0f, false), Ramp(6.0f, 0.0f, 1.0f, false));
	EXPECT_EQ(Ramp(0.1f, 0.0f, 1.0f, false), Ramp(0.6f, 0.0f, 1.0f, false));
	EXPECT_EQ(Ramp(1.0f, 2.0f, 1.0f, false), Ramp(1.0f, 0.5f, 1.0f, false));
	EXPECT_EQ(Ramp(1.0f, 0.0f, 9.0f, false), Ramp(1.0f, 0.0f, 2.0f, false));
}
}
