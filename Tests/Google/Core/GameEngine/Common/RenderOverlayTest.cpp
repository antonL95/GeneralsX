#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>

#include "GameClient/ConstructionBlend.h"
#include "GameClient/FloatingTextClock.h"
#include "GameClient/RenderPosition.h"
#include "GameClient/TransformBlend.h"

namespace
{
void makeTransform(float x, float y, float z, float out[12])
{
	const float values[12] = {
		1.0f, 0.0f, 0.0f, x,
		0.0f, 1.0f, 0.0f, y,
		0.0f, 0.0f, 1.0f, z,
	};
	std::memcpy(out, values, sizeof(values));
}

struct Spec
{
	float riseSpeedPerLogicFrame = 6.0f;
	float vanishRatePerLogicFrame = 1.0f;
	float timeOutSeconds = 1.0f;
};

float simulate(float renderFps, float seconds, const Spec& spec, float& alpha)
{
	FloatingTextClock::State state;
	const int steps = static_cast<int>(std::lround(seconds * renderFps));
	for (int i = 0; i < steps; ++i)
		FloatingTextClock::advance(state, 1.0f / renderFps);
	alpha = FloatingTextClock::alpha(state, 255.0f, spec.vanishRatePerLogicFrame, spec.timeOutSeconds);
	return FloatingTextClock::rise(state, spec.riseSpeedPerLogicFrame);
}

float lifetime(float renderFps, const Spec& spec)
{
	FloatingTextClock::State state;
	for (int i = 0; i < static_cast<int>(renderFps * 60.0f); ++i)
	{
		FloatingTextClock::advance(state, 1.0f / renderFps);
		if (FloatingTextClock::alpha(state, 255.0f, spec.vanishRatePerLogicFrame, spec.timeOutSeconds) <= 0.0f)
			return state.age;
	}
	return -1.0f;
}
}

TEST(RenderOverlayTest, AnchorAtPhaseHalfEqualsModelTranslation)
{
	float previous[12], current[12], blended[12];
	makeTransform(10.0f, 20.0f, 3.0f, previous);
	makeTransform(22.0f, 8.0f, 5.0f, current);
	TransformBlend::linear(previous, current, 0.5f, blended);

	float anchor[3];
	RenderPosition::translation(blended, anchor);
	EXPECT_FLOAT_EQ(anchor[0], 16.0f);
	EXPECT_FLOAT_EQ(anchor[1], 14.0f);
	EXPECT_FLOAT_EQ(anchor[2], 4.0f);
	const float column[3] = {blended[3], blended[7], blended[11]};
	EXPECT_EQ(std::memcmp(anchor, column, sizeof(anchor)), 0);
}

TEST(RenderOverlayTest, AnchorIsNotTheLogicPosition)
{
	float previous[12], current[12], blended[12];
	makeTransform(0.0f, 0.0f, 0.0f, previous);
	makeTransform(12.0f, 0.0f, 0.0f, current);
	TransformBlend::linear(previous, current, 0.5f, blended);
	float anchor[3];
	RenderPosition::translation(blended, anchor);
	EXPECT_NE(anchor[0], current[3]);
}

TEST(RenderOverlayTest, FloatingTextRisesThirtyPixelsAtOneSecondAtAnyRenderRate)
{
	const Spec spec;
	for (float fps : {30.0f, 60.0f, 120.0f})
	{
		float alpha = 0.0f;
		EXPECT_NEAR(simulate(fps, 1.0f, spec, alpha), 30.0f, 0.01f) << fps;
	}
}

TEST(RenderOverlayTest, FloatingTextFadesOutAtTheSameTimeAtAnyRenderRate)
{
	const Spec spec;
	const float at30 = lifetime(30.0f, spec);
	ASSERT_GT(at30, spec.timeOutSeconds);
	EXPECT_NEAR(lifetime(60.0f, spec), at30, 0.04f);
	EXPECT_NEAR(lifetime(120.0f, spec), at30, 0.04f);
}

TEST(RenderOverlayTest, FloatingTextKeepsFullAlphaUntilTheTimeout)
{
	const Spec spec;
	float alpha = 0.0f;
	simulate(60.0f, spec.timeOutSeconds, spec, alpha);
	EXPECT_FLOAT_EQ(alpha, 255.0f);
	simulate(60.0f, spec.timeOutSeconds + 0.5f, spec, alpha);
	EXPECT_LT(alpha, 255.0f);
}

namespace
{
float constructionAt(float renderFps, float seconds, float percentPerLogicFrame, bool blended)
{
	ConstructionBlend::State state;
	const float logicFps = 5.0f;
	const int steps = static_cast<int>(std::lround(seconds * renderFps));
	float shown = 0.0f;
	for (int i = 0; i < steps; ++i)
	{
		const float t = static_cast<float>(i + 1) / renderFps;
		const unsigned logicFrame = static_cast<unsigned>(t * logicFps);
		const float phase = t * logicFps - static_cast<float>(logicFrame);
		const float logicPercent = percentPerLogicFrame * static_cast<float>(logicFrame);
		shown = blended ? ConstructionBlend::advance(state, logicPercent, logicFrame, phase) : logicPercent;
	}
	return shown;
}
}

TEST(RenderOverlayTest, ConstructionProgressFollowsRenderTimeBetweenLogicFrames)
{
	for (float fps : {30.0f, 60.0f, 120.0f})
	{
		const float at = constructionAt(fps, 1.5f, 2.0f, true);
		EXPECT_NEAR(at, 2.0f * 5.0f * 1.5f - 2.0f, 0.01f) << fps;
	}
}

TEST(RenderOverlayTest, ConstructionProgressMovesOnEveryRenderFrame)
{
	ConstructionBlend::State state;
	float previous = ConstructionBlend::advance(state, 0.0f, 0, 0.0f);
	int moved = 0;
	for (int i = 1; i <= 24; ++i)
	{
		const float t = static_cast<float>(i) / 60.0f;
		const unsigned logicFrame = static_cast<unsigned>(t * 5.0f);
		const float phase = t * 5.0f - static_cast<float>(logicFrame);
		const float shown = ConstructionBlend::advance(state, 2.0f * static_cast<float>(logicFrame), logicFrame, phase);
		if (i >= 13 && shown > previous)
			++moved;
		previous = shown;
	}
	EXPECT_EQ(moved, 12);
}

TEST(RenderOverlayTest, ConstructionProgressStaysPutWhenLogicDoesNotChangeIt)
{
	ConstructionBlend::State state;
	ConstructionBlend::advance(state, 40.0f, 7, 0.0f);
	EXPECT_FLOAT_EQ(ConstructionBlend::advance(state, 40.0f, 8, 0.0f), 40.0f);
	EXPECT_FLOAT_EQ(ConstructionBlend::advance(state, 40.0f, 8, 0.7f), 40.0f);
}
