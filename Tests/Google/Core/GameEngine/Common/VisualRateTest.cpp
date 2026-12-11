#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <set>
#include <vector>

#include "GameClient/ClientTime.h"
#include "GameClient/ScriptFadeCurve.h"
#include "GameClient/TornadoSpiral.h"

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

namespace
{
constexpr int RENDER_RATES[] = {30, 60, 120};

float logicRatio(int renderFps)
{
	return std::min(1.0f, static_cast<float>(LOGIC_FPS) / static_cast<float>(renderFps));
}

template <class Step>
double secondsUntilDone(int renderFps, Step&& step)
{
	const double dt = 1.0 / renderFps;
	for (int i = 1; i <= renderFps * 60; ++i)
		if (step(logicRatio(renderFps)))
			return i * dt;
	return -1.0;
}
}

TEST(VisualRateTest, DrawableFadeOfTicksLastsTicksOverLogicRate)
{
	for (const int fps : RENDER_RATES)
	{
		float elapsed = 0.0f;
		const double seconds = secondsUntilDone(fps, [&](float ratio) {
			elapsed += ClientTime::logicFramesFromClientScale(ClientTime::timeScale(ratio));
			return elapsed >= 10.0f;
		});
		EXPECT_NEAR(seconds, 2.0, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, TreeSinkOfTicksLastsTicksOverLogicRate)
{
	for (const int fps : RENDER_RATES)
	{
		float left = 50.0f;
		const double seconds = secondsUntilDone(fps, [&](float ratio) {
			left = ClientTime::countdown(left, ClientTime::logicTimeScale(ratio));
			return left <= 0.0f;
		});
		EXPECT_NEAR(seconds, 10.0, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, WorldAnimationRisesItsPerSecondValueInOneSecond)
{
	for (const int fps : RENDER_RATES)
	{
		float z = 0.0f;
		for (int i = 0; i < fps; ++i)
			z += ClientTime::perSecondStep(25.0f, ClientTime::timeScale(logicRatio(fps)));
		EXPECT_NEAR(z, 25.0f, 0.01f) << fps;
	}
}

TEST(VisualRateTest, OrderMarkerLastsFortyClientFrames)
{
	for (const int fps : RENDER_RATES)
	{
		const unsigned int start = 3;
		const double seconds = secondsUntilDone(fps, [&, frame = static_cast<double>(start)](float ratio) mutable {
			frame += ratio;
			return ClientTime::clientFramesSince(frame, start) > 40.0;
		});
		EXPECT_NEAR(seconds, 40.0 / ClientTime::FRAMES_PER_SECOND, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, AttackMarkerAndFormationFadeUseClientFrames)
{
	for (const int fps : RENDER_RATES)
	{
		double attack = 0.0;
		const double a = secondsUntilDone(fps, [&](float ratio) {
			attack += ratio;
			return ClientTime::clientFramesSince(attack, 0) > 32.0;
		});
		EXPECT_NEAR(a, 32.0 / ClientTime::FRAMES_PER_SECOND, 1.5 / fps + 1e-6) << fps;
		double fade = 0.0;
		const double f = secondsUntilDone(fps, [&](float ratio) {
			fade += ratio;
			return ClientTime::clientFramesSince(fade, 0) >= 15.0;
		});
		EXPECT_NEAR(f, 0.5, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, MinimapOverlayRefreshesOncePerLogicFrame)
{
	for (const int fps : RENDER_RATES)
	{
		unsigned int last = 0xFFFFFFFFu;
		int refreshes = 0;
		double frame = 0.0;
		for (int i = 0; i < fps * 10; ++i)
		{
			frame += logicRatio(fps);
			const unsigned int logicFrame = static_cast<unsigned int>(frame);
			if (ClientTime::refreshDue(logicFrame, last, 6))
			{
				last = logicFrame;
				++refreshes;
			}
		}
		EXPECT_NEAR(refreshes, 10 * LOGIC_FPS, 1) << fps;
	}
}

TEST(VisualRateTest, FlashFiresOncePerPeriodAtAnyRenderRate)
{
	for (const int fps : RENDER_RATES)
	{
		long long last = -1;
		int flashes = 0;
		double frame = 0.0;
		for (int i = 0; i < fps * 6; ++i)
		{
			frame += logicRatio(fps);
			if (ClientTime::periodsCrossed(ClientTime::clientFrames(frame), last, 15) > 0)
				++flashes;
		}
		EXPECT_EQ(flashes, 12) << fps;
	}
	EXPECT_EQ(ClientTime::flashCountForSeconds(3, 15), 6);
}

TEST(VisualRateTest, PlacementRefreshRunsEveryTwoClientFrames)
{
	for (const int fps : {60, 120})
	{
		long long last = -1;
		int refreshes = 0;
		double frame = 0.0;
		for (int i = 0; i < fps * 4; ++i)
		{
			frame += logicRatio(fps);
			if (ClientTime::periodsCrossed(ClientTime::clientFrames(frame), last, 2) > 0)
				++refreshes;
		}
		EXPECT_NEAR(refreshes, 4 * ClientTime::FRAMES_PER_SECOND / 2, 2) << fps;
	}
}

TEST(VisualRateTest, ViewShakeStepsThirtyTimesPerSecond)
{
	for (const int fps : RENDER_RATES)
	{
		double last = 0.0;
		double frame = 0.0;
		int steps = 0;
		for (int i = 0; i < fps; ++i)
		{
			frame += logicRatio(fps);
			steps += ClientTime::stepsDue(ClientTime::clientFrames(frame), last, 1.0f);
		}
		EXPECT_NEAR(steps, ClientTime::FRAMES_PER_SECOND, 1) << fps;
	}
}

TEST(VisualRateTest, PushAsideGuardIsOneLogicFrame)
{
	EXPECT_EQ(ClientTime::logicFramesFromClientFrames(3), 1);
	EXPECT_EQ(ClientTime::logicFramesFromClientFrames(6), 1);
	EXPECT_EQ(ClientTime::logicFramesFromClientFrames(7), 2);
}

TEST(VisualRateTest, ScriptedCameraMoveLastsItsMilliseconds)
{
	for (const int fps : RENDER_RATES)
	{
		const float total = ClientTime::logicFramesFromMs(4000.0f);
		float current = 0.0f;
		const double seconds = secondsUntilDone(fps, [&](float ratio) {
			current += ClientTime::logicTimeScale(ratio);
			return current >= total;
		});
		EXPECT_NEAR(seconds, 4.0, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, CinematicTextLastsItsSeconds)
{
	for (const int fps : RENDER_RATES)
	{
		float left = static_cast<float>(LOGIC_FPS * 3);
		const double seconds = secondsUntilDone(fps, [&](float ratio) {
			left = ClientTime::countdown(left, ClientTime::logicTimeScale(ratio));
			return left <= 0.0f;
		});
		EXPECT_NEAR(seconds, 3.0, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, LightPulseLastsItsTicksOverLogicRate)
{
	for (const int fps : RENDER_RATES)
	{
		float increase = 2.0f;
		float decay = 5.0f;
		const double seconds = secondsUntilDone(fps, [&](float ratio) {
			if (increase > 0.0f)
				increase = ClientTime::countdown(increase, ClientTime::logicTimeScale(ratio));
			else
				decay = ClientTime::countdown(decay, ClientTime::logicTimeScale(ratio));
			return decay <= 0.0f;
		});
		EXPECT_NEAR(seconds, 7.0 / LOGIC_FPS, 2.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, BushPushAsideMovesOutwardInItsFrames)
{
	for (const int fps : RENDER_RATES)
	{
		float pushed = 0.0f;
		const float perFrame = 1.0f / 2.0f;
		const double seconds = secondsUntilDone(fps, [&](float ratio) {
			pushed += perFrame * ClientTime::logicTimeScale(ratio);
			return pushed >= 1.0f;
		});
		EXPECT_NEAR(seconds, 2.0 / LOGIC_FPS, 1.5 / fps + 1e-6) << fps;
	}
}

TEST(VisualRateTest, TintTimesInMillisecondsBecomeClientFrames)
{
	EXPECT_EQ(ClientTime::clientFramesFromMs(0), 0u);
	EXPECT_EQ(ClientTime::clientFramesFromMs(100), 3u);
	EXPECT_EQ(ClientTime::clientFramesFromMs(700), 21u);
	EXPECT_EQ(ClientTime::clientFramesFromMs(1000), static_cast<unsigned int>(ClientTime::FRAMES_PER_SECOND));
	EXPECT_EQ(ClientTime::clientFramesFromMs(10), 0u);
}

TEST(VisualRateTest, TornadoSpiralMovesTheSameAtAnyRenderRate)
{
	const float acceleration = 3.0f;
	const float diameter = 120.0f;
	const float rotations = 2.0f;
	const double perRender5 = static_cast<double>(LOGIC_FPS);
	TornadoSpiral::State reference{70.0f, 0.0f};
	for (int i = 0; i < LOGIC_FPS * 4; ++i)
		reference = TornadoSpiral::advance(reference, 1.0f, acceleration, rotations, diameter);
	for (const int fps : RENDER_RATES)
	{
		TornadoSpiral::State state{70.0f, 0.0f};
		const float step = static_cast<float>(perRender5 / fps);
		for (int i = 0; i < fps * 4; ++i)
			state = TornadoSpiral::advance(state, step, acceleration, rotations, diameter);
		EXPECT_NEAR(state.position, reference.position, 0.05f) << fps;
		EXPECT_NEAR(state.angle, reference.angle, std::fabs(reference.angle) * 0.1f + 0.01f) << fps;
	}
}

TEST(VisualRateTest, RadarAttackGlowLastsFiveSecondsAtAnyRenderRate)
{
	for (const int fps : RENDER_RATES)
	{
		ClientTime::TimedFlash glow;
		double frame = 0.0;
		glow.begin(ClientTime::clientFrames(frame));
		int toggles = 0;
		int steps = 0;
		for (; steps < fps * 10; ++steps)
		{
			frame += logicRatio(fps);
			const ClientTime::TimedFlash::Result result = glow.update(ClientTime::clientFrames(frame), 5 * ClientTime::FRAMES_PER_SECOND, 15);
			toggles += result.toggles;
			if (result.finished)
				break;
		}
		EXPECT_NEAR(static_cast<double>(steps) / fps, 5.0, 2.0 / fps) << fps;
		EXPECT_NEAR(toggles, 10, 1) << fps;
	}
}
