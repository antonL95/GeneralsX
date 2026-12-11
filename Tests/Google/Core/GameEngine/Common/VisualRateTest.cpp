#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "GameClient/ClientTime.h"
#include "GameClient/ScriptFadeCurve.h"

namespace
{
constexpr int LOGIC_FPS = LogicRate::FRAMES_PER_SECOND;

std::vector<double> renderFramesOverOneSecond(int renderFps)
{
	std::vector<double> frames;
	const double perRender = static_cast<double>(LOGIC_FPS) / renderFps;
	for (int i = 1; i <= renderFps; ++i)
		frames.push_back(perRender * i);
	return frames;
}
}

TEST(VisualRateTest, ScriptFadeInterpolatesBetweenLogicStepsAtEveryRenderRate)
{
	const ScriptFadeCurve::Spec spec{10, 5, 10, 0.0f, 1.0f};
	for (const int fps : {60, 120})
	{
		std::set<float> distinct;
		float last = -1.0f;
		for (const double frame : renderFramesOverOneSecond(fps))
		{
			const float value = ScriptFadeCurve::valueAt(spec, frame);
			EXPECT_GE(value, last) << fps;
			last = value;
			distinct.insert(value);
		}
		EXPECT_GE(static_cast<int>(distinct.size()), fps / 2) << fps;
	}
}

TEST(VisualRateTest, ScriptFadeMatchesTheSteppedCurveOnLogicFrames)
{
	const ScriptFadeCurve::Spec spec{10, 5, 10, 0.2f, 0.9f};
	EXPECT_FLOAT_EQ(ScriptFadeCurve::valueAt(spec, 0.0), 0.2f);
	EXPECT_FLOAT_EQ(ScriptFadeCurve::valueAt(spec, 10.0), 0.9f);
	EXPECT_FLOAT_EQ(ScriptFadeCurve::valueAt(spec, 12.0), 0.9f);
	EXPECT_NEAR(ScriptFadeCurve::valueAt(spec, 20.0), 0.9f + (5.0f / 11.0f) * (0.2f - 0.9f), 1e-5f);
	EXPECT_FLOAT_EQ(ScriptFadeCurve::valueAt(spec, 40.0), 0.2f);
}

TEST(VisualRateTest, ScriptFadeWithoutIncreaseStartsAtMaximum)
{
	const ScriptFadeCurve::Spec spec{0, 5, 10, 0.0f, 1.0f};
	EXPECT_FLOAT_EQ(ScriptFadeCurve::valueAt(spec, 0.0), 1.0f);
}
