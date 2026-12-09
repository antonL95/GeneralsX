#include <gtest/gtest.h>

#include <cstdlib>
#include <vector>

#include "GameClient/ClientTime.h"

namespace
{
float logicTimeScaleOverFpsRatio(int logicTimeScaleFps, float renderFps)
{
	return std::min(1.0f, static_cast<float>(logicTimeScaleFps) / renderFps);
}

struct ParticleClock
{
	ClientTime::FrameSplitter splitter;
	int clientFramesPerLogicFrame;
	unsigned int frame = 0;
	unsigned int stepBase = 0;
	unsigned int ticks = 0;
	float integrated = 0.0f;

	explicit ParticleClock(int logicFps) : clientFramesPerLogicFrame(ClientTime::framesPerLogicFrame(logicFps)) {}

	void tick(unsigned int at)
	{
		frame = at;
		++ticks;
	}

	void advance(float phase)
	{
		splitter.advance(phase, clientFramesPerLogicFrame,
			[this](float scale) { integrated += scale; },
			[this](int subFrame) { tick(stepBase + static_cast<unsigned int>(subFrame)); });
	}

	void logicStep(unsigned int logicFrame)
	{
		advance(1.0f);
		splitter.startLogicFrame();
		stepBase = logicFrame * static_cast<unsigned int>(clientFramesPerLogicFrame);
		tick(stepBase);
	}
};

unsigned int particleAgeAfterGameTime(int logicFps, int renderFps, int renderFrames)
{
	ParticleClock clock(logicFps);
	const float perRender = logicTimeScaleOverFpsRatio(logicFps, static_cast<float>(renderFps));
	unsigned int logicFrame = 0;
	unsigned int created = 0;
	int rendersSinceStep = 0;
	for (int render = 0; render <= renderFrames; ++render)
	{
		const bool step = render == 0 || (render * logicFps) / renderFps != ((render - 1) * logicFps) / renderFps;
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

unsigned int particleAgeAfterOneGameSecond(int logicFps, int renderFps)
{
	return particleAgeAfterGameTime(logicFps, renderFps, renderFps);
}
}

TEST(FramePacerClientTimeTest, ClientFramesPerLogicFrame)
{
	EXPECT_EQ(ClientTime::framesPerLogicFrame(30), 1);
	EXPECT_EQ(ClientTime::framesPerLogicFrame(5), 6);
}

TEST(FramePacerClientTimeTest, ClientTimeScaleEqualAtBothRates)
{
	EXPECT_FLOAT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(30, 60.0f), 30), 0.5f);
	EXPECT_FLOAT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(5, 60.0f), 5), 0.5f);
	EXPECT_FLOAT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(30, 144.0f), 30),
		ClientTime::timeScale(logicTimeScaleOverFpsRatio(5, 144.0f), 5));
}

TEST(FramePacerClientTimeTest, ClientTimeScaleAtThirtyIsTheLogicRatioUnchanged)
{
	for (const float renderFps : {30.0f, 45.0f, 60.0f, 144.0f})
	{
		const float ratio = logicTimeScaleOverFpsRatio(30, renderFps);
		EXPECT_EQ(ClientTime::timeScale(ratio, 30), ratio);
	}
}

TEST(FramePacerClientTimeTest, ClientTimeScaleZeroWhenPaused)
{
	EXPECT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(0, 60.0f), 30), 0.0f);
	EXPECT_EQ(ClientTime::timeScale(logicTimeScaleOverFpsRatio(0, 60.0f), 5), 0.0f);
}

TEST(FramePacerClientTimeTest, SplitterAtThirtyIntegratesThePhaseDifference)
{
	ClientTime::FrameSplitter splitter;
	std::vector<float> scales;
	int ticks = 0;
	auto integrate = [&](float scale) { scales.push_back(scale); };
	auto tick = [&](int) { ++ticks; };
	splitter.startLogicFrame();
	splitter.advance(0.25f, 1, integrate, tick);
	splitter.advance(0.25f, 1, integrate, tick);
	splitter.advance(0.75f, 1, integrate, tick);
	splitter.advance(1.0f, 1, integrate, tick);
	splitter.advance(1.0f, 1, integrate, tick);
	ASSERT_EQ(scales.size(), 3u);
	EXPECT_EQ(scales[0], 0.25f);
	EXPECT_EQ(scales[1], 0.75f - 0.25f);
	EXPECT_EQ(scales[2], 1.0f - 0.75f);
	EXPECT_EQ(ticks, 0);
}

TEST(FramePacerClientTimeTest, SplitterAtFiveTicksAtEveryClientFrameBoundary)
{
	ClientTime::FrameSplitter splitter;
	std::vector<int> ticks;
	float integrated = 0.0f;
	splitter.startLogicFrame();
	splitter.advance(0.5f, 6, [&](float scale) { integrated += scale; }, [&](int subFrame) { ticks.push_back(subFrame); });
	EXPECT_EQ(ticks, (std::vector<int>{1, 2}));
	EXPECT_FLOAT_EQ(integrated, 3.0f);
	splitter.advance(1.0f, 6, [&](float scale) { integrated += scale; }, [&](int subFrame) { ticks.push_back(subFrame); });
	EXPECT_EQ(ticks, (std::vector<int>{1, 2, 3, 4, 5}));
	EXPECT_FLOAT_EQ(integrated, 6.0f);
}

TEST(FramePacerClientTimeTest, SplitterResetMeansTheFrameIsComplete)
{
	ClientTime::FrameSplitter splitter;
	int calls = 0;
	splitter.advance(1.0f, 6, [&](float) { ++calls; }, [&](int) { ++calls; });
	EXPECT_EQ(calls, 0);
}

TEST(FramePacerClientTimeTest, ParticleAgeAfterOneGameSecondIsThirty)
{
	EXPECT_EQ(particleAgeAfterOneGameSecond(30, 60), 30u);
	EXPECT_EQ(particleAgeAfterOneGameSecond(5, 60), 30u);
	EXPECT_EQ(particleAgeAfterOneGameSecond(5, 144), particleAgeAfterOneGameSecond(30, 144));
	EXPECT_EQ(particleAgeAfterOneGameSecond(5, 30), 30u);
}

TEST(FramePacerClientTimeTest, ParticleAgeMatchesThirtyHzAtEveryRenderFrame)
{
	for (const int renderFps : {30, 60, 90, 120})
	{
		for (int renderFrames = 0; renderFrames < 3 * renderFps; ++renderFrames)
		{
			EXPECT_EQ(particleAgeAfterGameTime(5, renderFps, renderFrames), particleAgeAfterGameTime(30, renderFps, renderFrames))
				<< "render fps " << renderFps << " frames " << renderFrames;
		}
	}
}

TEST(FramePacerClientTimeTest, ParticleClockAdvancesOneFramePerTick)
{
	ParticleClock clock(5);
	clock.logicStep(0);
	clock.advance(1.0f);
	clock.logicStep(1);
	EXPECT_EQ(clock.ticks, 7u);
	EXPECT_EQ(clock.frame, 6u);
	EXPECT_FLOAT_EQ(clock.integrated, 6.0f);
}

TEST(FramePacerClientTimeTest, ParticleAgeWithinOneClientFrameAtUnevenRenderRates)
{
	for (const int renderFps : {45, 72, 144, 165})
	{
		for (int renderFrames = 0; renderFrames < 3 * renderFps; ++renderFrames)
		{
			const int five = static_cast<int>(particleAgeAfterGameTime(5, renderFps, renderFrames));
			const int thirty = static_cast<int>(particleAgeAfterGameTime(30, renderFps, renderFrames));
			EXPECT_LE(std::abs(five - thirty), 1) << "render fps " << renderFps << " frames " << renderFrames;
		}
		EXPECT_EQ(particleAgeAfterGameTime(5, renderFps, 3 * renderFps), particleAgeAfterGameTime(30, renderFps, 3 * renderFps));
	}
}

TEST(FramePacerClientTimeTest, PerClientFrameInputsAreUnchangedAtThirty)
{
	EXPECT_EQ(ClientTime::perClientFrame(3.7f, 1), 3.7f);
	EXPECT_EQ(ClientTime::perClientFrameSquared(-0.25f, 1), -0.25f);
}

TEST(FramePacerClientTimeTest, VelocityPerClientFrameAtFiveEqualsThirtyHzVelocity)
{
	const float perThirtyHzFrame = 1.5f;
	const float perFiveHzStep = perThirtyHzFrame * 6.0f;
	EXPECT_FLOAT_EQ(ClientTime::perClientFrame(perFiveHzStep, 6), perThirtyHzFrame);
}

TEST(FramePacerClientTimeTest, AccelerationPerClientFrameAtFiveEqualsThirtyHzAcceleration)
{
	const float velocityChangePerThirtyHzFrame = 0.02f;
	const float stepVelocityChangePerFiveHzStep = velocityChangePerThirtyHzFrame * 36.0f;
	EXPECT_FLOAT_EQ(ClientTime::perClientFrameSquared(stepVelocityChangePerFiveHzStep, 6), velocityChangePerThirtyHzFrame);
}

namespace
{
struct TiltSpring
{
	float tilt = 0.0f;
	float rate = 0.0f;

	void step(float lateralVelocity, float lateralAcceleration)
	{
		rate += -0.1f * tilt - 0.3f * rate;
		tilt += rate;
		rate += -0.05f * lateralAcceleration;
		tilt += -0.01f * lateralVelocity;
	}
};

float tiltAfterOneSecond(int logicFps, float speedPerSecond, float accelerationPerSecondSquared)
{
	const int clientFrames = ClientTime::framesPerLogicFrame(logicFps);
	const float stepSeconds = 1.0f / static_cast<float>(logicFps);
	const float velocityPerStep = speedPerSecond * stepSeconds;
	const float accelerationPerStep = accelerationPerSecondSquared * stepSeconds * stepSeconds;
	TiltSpring spring;
	for (int logicStep = 0; logicStep < logicFps; ++logicStep)
	{
		for (int frame = 0; frame < clientFrames; ++frame)
		{
			spring.step(ClientTime::perClientFrame(velocityPerStep, clientFrames),
				ClientTime::perClientFrameSquared(accelerationPerStep, clientFrames));
		}
	}
	return spring.tilt;
}
}

TEST(FramePacerClientTimeTest, TiltDrivenByConvertedInputsMatchesThirtyHzAfterOneSecond)
{
	const float thirty = tiltAfterOneSecond(30, 60.0f, 90.0f);
	const float five = tiltAfterOneSecond(5, 60.0f, 90.0f);
	EXPECT_NE(thirty, 0.0f);
	EXPECT_NEAR(five, thirty, 1.0e-5f);
}
