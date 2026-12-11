#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

#include "GameClient/ClientTime.h"

namespace
{
constexpr int LOGIC_FPS = LogicRate::FRAMES_PER_SECOND;
constexpr int CLIENT_FRAMES = ClientTime::FRAMES_PER_LOGIC_STEP;

float logicTimeScaleOverFpsRatio(float renderFps)
{
	return std::min(1.0f, static_cast<float>(LOGIC_FPS) / renderFps);
}

struct ParticleClock
{
	ClientTime::FrameSplitter splitter;
	unsigned int frame = 0;
	unsigned int stepBase = 0;
	unsigned int ticks = 0;
	float integrated = 0.0f;

	void tick(unsigned int at)
	{
		frame = at;
		++ticks;
	}

	void advance(float phase)
	{
		splitter.advance(phase,
			[this](float scale) { integrated += scale; },
			[this](int subFrame) { tick(stepBase + static_cast<unsigned int>(subFrame)); });
	}

	void logicStep(unsigned int logicFrame)
	{
		advance(1.0f);
		splitter.startLogicFrame();
		stepBase = logicFrame * static_cast<unsigned int>(CLIENT_FRAMES);
		tick(stepBase);
	}
};

unsigned int particleAgeAfterGameTime(int renderFps, int renderFrames)
{
	ParticleClock clock;
	const float perRender = logicTimeScaleOverFpsRatio(static_cast<float>(renderFps));
	unsigned int logicFrame = 0;
	unsigned int created = 0;
	int rendersSinceStep = 0;
	for (int render = 0; render <= renderFrames; ++render)
	{
		const bool step = render == 0 || (render * LOGIC_FPS) / renderFps != ((render - 1) * LOGIC_FPS) / renderFps;
		if (step)
		{
			++logicFrame;
			clock.logicStep(logicFrame);
			rendersSinceStep = 0;
		}
		++rendersSinceStep;
		clock.advance(std::min(1.0f, static_cast<float>(rendersSinceStep) * perRender));
		if (render == 0)
			created = clock.frame;
	}
	return clock.frame - created;
}
}

TEST(FramePacerClientTimeTest, ClientTimeScaleIsTheLogicRatioTimesSix)
{
	EXPECT_FLOAT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(60.0f)), 0.5f);
	EXPECT_FLOAT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(30.0f)), 1.0f);
	EXPECT_FLOAT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(144.0f)), 30.0f / 144.0f);
}

TEST(FramePacerClientTimeTest, ClientTimeScaleZeroWhenPaused)
{
	EXPECT_EQ(ClientTime::timeScale(0.0f), 0.0f);
}

TEST(FramePacerClientTimeTest, SplitterTicksAtEveryClientFrameBoundary)
{
	ClientTime::FrameSplitter splitter;
	std::vector<int> ticks;
	float integrated = 0.0f;
	splitter.startLogicFrame();
	splitter.advance(0.5f, [&](float scale) { integrated += scale; }, [&](int subFrame) { ticks.push_back(subFrame); });
	EXPECT_EQ(ticks, (std::vector<int>{1, 2}));
	EXPECT_FLOAT_EQ(integrated, 3.0f);
	splitter.advance(1.0f, [&](float scale) { integrated += scale; }, [&](int subFrame) { ticks.push_back(subFrame); });
	EXPECT_EQ(ticks, (std::vector<int>{1, 2, 3, 4, 5}));
	EXPECT_FLOAT_EQ(integrated, 6.0f);
}

TEST(FramePacerClientTimeTest, SplitterResetMeansTheFrameIsComplete)
{
	ClientTime::FrameSplitter splitter;
	int calls = 0;
	splitter.advance(1.0f, [&](float) { ++calls; }, [&](int) { ++calls; });
	EXPECT_EQ(calls, 0);
}

TEST(FramePacerClientTimeTest, ParticleAgeAfterOneGameSecondIsThirty)
{
	EXPECT_EQ(particleAgeAfterGameTime(60, 60), 30u);
	EXPECT_EQ(particleAgeAfterGameTime(30, 30), 30u);
	EXPECT_EQ(particleAgeAfterGameTime(144, 144), 30u);
}

TEST(FramePacerClientTimeTest, ParticleClockAdvancesOneFramePerTick)
{
	ParticleClock clock;
	clock.logicStep(0);
	clock.advance(1.0f);
	clock.logicStep(1);
	EXPECT_EQ(clock.ticks, 7u);
	EXPECT_EQ(clock.frame, 6u);
	EXPECT_FLOAT_EQ(clock.integrated, 6.0f);
}

TEST(FramePacerClientTimeTest, VelocityPerClientFrameIsAThirtyHzVelocity)
{
	const float perThirtyHzFrame = 1.5f;
	const float perLogicStep = perThirtyHzFrame * 6.0f;
	EXPECT_FLOAT_EQ(ClientTime::perClientFrame(perLogicStep, CLIENT_FRAMES), perThirtyHzFrame);
}

TEST(FramePacerClientTimeTest, AccelerationPerClientFrameIsAThirtyHzAcceleration)
{
	const float velocityChangePerThirtyHzFrame = 0.02f;
	const float stepVelocityChange = velocityChangePerThirtyHzFrame * 36.0f;
	EXPECT_FLOAT_EQ(ClientTime::perClientFrameSquared(stepVelocityChange, CLIENT_FRAMES), velocityChangePerThirtyHzFrame);
}

namespace
{
float periodUnitsAfterOneSecond(int renderFps, bool logicTime)
{
	const float ratio = logicTimeScaleOverFpsRatio(static_cast<float>(renderFps));
	const float scale = logicTime ? ClientTime::logicTimeScale(ratio) : ClientTime::timeScale(ratio);
	float units = 0.0f;
	for (int render = 0; render < renderFps; ++render)
		units += scale;
	return units;
}
}

TEST(FramePacerClientTimeTest, BreezePeriodAdvancesByLogicFramesNotClientFrames)
{
	EXPECT_NEAR(periodUnitsAfterOneSecond(30, true), 5.0f, 1e-3f);
	EXPECT_NEAR(periodUnitsAfterOneSecond(60, true), 5.0f, 1e-3f);
	EXPECT_NEAR(periodUnitsAfterOneSecond(120, true), 5.0f, 1e-3f);
	EXPECT_NEAR(periodUnitsAfterOneSecond(60, false), 30.0f, 1e-3f);
}

namespace
{
double renderFrameAfter(int renderFps, int seconds, std::vector<double>& samples)
{
	const float ratio = logicTimeScaleOverFpsRatio(static_cast<float>(renderFps));
	unsigned int logicFrame = 0;
	float phase = 0.0f;
	for (int render = 0; render < renderFps * seconds; ++render)
	{
		if (render % (renderFps / LOGIC_FPS) == 0)
		{
			++logicFrame;
			phase = ratio;
		}
		else
			phase = std::min(1.0f, phase + ratio);
		samples.push_back(ClientTime::renderFrame(logicFrame, phase));
	}
	return samples.back();
}
}

TEST(FramePacerClientTimeTest, RenderFrameAdvancesSmoothlyAtEveryRenderRate)
{
	for (const int fps : {30, 60, 120})
	{
		std::vector<double> samples;
		const double end = renderFrameAfter(fps, 2, samples);
		EXPECT_NEAR(end, 10.0 + 1.0, 0.01) << fps;
		double biggest = 0.0;
		for (size_t i = 1; i < samples.size(); ++i)
		{
			EXPECT_GT(samples[i], samples[i - 1]) << fps;
			biggest = std::max(biggest, samples[i] - samples[i - 1]);
		}
		EXPECT_LT(biggest, 1.0 / (fps / LOGIC_FPS) + 0.01) << fps;
	}
}

TEST(FramePacerClientTimeTest, LogicFramesFromMillisecondsUsesTheLogicRate)
{
	EXPECT_FLOAT_EQ(ClientTime::logicFramesFromMs(200), 1.0f);
	EXPECT_FLOAT_EQ(ClientTime::logicFramesFromMs(1000), static_cast<float>(LOGIC_FPS));
}

TEST(FramePacerClientTimeTest, DampingOverFramesGivesTheSameResultAtAnyRenderRate)
{
	const float perClientFrame = 0.2f;
	auto settle = [&](int renderFps)
	{
		float angle = 0.0f;
		const float framesPerRender = static_cast<float>(ClientTime::FRAMES_PER_SECOND) / static_cast<float>(renderFps);
		for (int i = 0; i < renderFps; ++i)
			angle += (1.0f - angle) * ClientTime::dampingOverFrames(perClientFrame, framesPerRender);
		return angle;
	};
	EXPECT_NEAR(settle(30), settle(60), 1e-4f);
	EXPECT_NEAR(settle(60), settle(120), 1e-4f);
	EXPECT_NEAR(settle(30), 1.0f - std::pow(1.0f - perClientFrame, 30.0f), 1e-4f);
}

namespace
{
int stepsOverOneSecond(int renderFps, float delayMs)
{
	const float delayFrames = ClientTime::logicFramesFromMs(delayMs);
	const double perRender = static_cast<double>(LOGIC_FPS) / renderFps;
	double last = 0.0;
	int steps = 0;
	for (int render = 1; render <= renderFps; ++render)
		steps += ClientTime::stepsDue(perRender * render, last, delayFrames);
	return steps;
}
}

TEST(FramePacerClientTimeTest, AnimationStepsFollowTheAuthoredDelayAtAnyRenderRate)
{
	for (const int fps : {60, 120})
	{
		EXPECT_NEAR(stepsOverOneSecond(fps, 100.0f), 10, 1) << fps;
		EXPECT_NEAR(stepsOverOneSecond(fps, 66.0f), 15, 1) << fps;
		EXPECT_NEAR(stepsOverOneSecond(fps, 30.0f), 33, 1) << fps;
	}
}

TEST(FramePacerClientTimeTest, ZeroDelayStepsOncePerCall)
{
	double last = 0.0;
	EXPECT_EQ(ClientTime::stepsDue(0.5, last, 0.0f), 1);
	EXPECT_EQ(ClientTime::stepsDue(0.6, last, 0.0f), 1);
}
