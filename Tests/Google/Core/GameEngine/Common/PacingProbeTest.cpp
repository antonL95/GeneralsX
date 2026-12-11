#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "Common/PacingProbe.h"

namespace
{
PacingProbe::Iteration iteration(unsigned int logicFrames, double totalMs, double logicMs, double drawMs, double updateTime, double phase)
{
	PacingProbe::Iteration value;
	value.logicFrames = logicFrames;
	value.totalMs = totalMs;
	value.logicMs = logicMs;
	value.drawMs = drawMs;
	value.updateTime = updateTime;
	value.phase = phase;
	return value;
}
}

TEST(PacingProbe, StaysOpenUntilAWallSecondPassed)
{
	PacingProbe probe;
	probe.begin(10.0, 500);
	EXPECT_FALSE(probe.record(iteration(1, 20.0, 15.0, 5.0, 0.016, 0.2), 10.4, 900));
	EXPECT_FALSE(probe.record(iteration(0, 16.0, 0.0, 16.0, 0.016, 0.6), 10.99, 1490));
}

TEST(PacingProbe, ClosesWindowWithAggregates)
{
	PacingProbe probe;
	probe.begin(10.0, 500);
	EXPECT_FALSE(probe.record(iteration(1, 20.0, 15.0, 5.0, 0.016, 0.2), 10.4, 900));
	EXPECT_FALSE(probe.record(iteration(2, 90.0, 80.0, 10.0, 0.090, 0.9), 10.7, 1200));
	EXPECT_TRUE(probe.record(iteration(0, 16.0, 0.0, 16.0, 0.016, 0.05), 11.25, 1750));
	const PacingProbe::Window &window = probe.last();
	EXPECT_DOUBLE_EQ(window.wallSeconds, 1.25);
	EXPECT_EQ(window.logicFrames, 3u);
	EXPECT_EQ(window.iterations, 3u);
	EXPECT_EQ(window.maxLogicPerIteration, 2u);
	EXPECT_NEAR(window.updateTimeSum, 0.122, 1e-9);
	EXPECT_DOUBLE_EQ(window.phaseMin, 0.05);
	EXPECT_DOUBLE_EQ(window.phaseMax, 0.9);
	EXPECT_EQ(window.syncDelta, 1250u);
	EXPECT_DOUBLE_EQ(window.slowestMs, 90.0);
	EXPECT_DOUBLE_EQ(window.slowestLogicMs, 80.0);
	EXPECT_DOUBLE_EQ(window.slowestDrawMs, 10.0);
}

TEST(PacingProbe, NextWindowStartsEmpty)
{
	PacingProbe probe;
	probe.begin(0.0, 0);
	EXPECT_TRUE(probe.record(iteration(3, 120.0, 100.0, 20.0, 0.12, 0.5), 1.0, 1000));
	EXPECT_FALSE(probe.record(iteration(1, 10.0, 8.0, 2.0, 0.01, 0.3), 1.5, 1500));
	EXPECT_TRUE(probe.record(iteration(1, 11.0, 9.0, 2.0, 0.01, 0.4), 2.0, 2000));
	const PacingProbe::Window &window = probe.last();
	EXPECT_EQ(window.logicFrames, 2u);
	EXPECT_EQ(window.iterations, 2u);
	EXPECT_EQ(window.maxLogicPerIteration, 1u);
	EXPECT_DOUBLE_EQ(window.slowestMs, 11.0);
	EXPECT_EQ(window.syncDelta, 1000u);
}

TEST(PacingProbe, FormatsOneLine)
{
	PacingProbe probe;
	probe.begin(0.0, 0);
	probe.record(iteration(1, 12.5, 10.0, 2.5, 0.2, 0.5), 1.0, 1000);
	char line[256];
	probe.format(line, sizeof(line));
	EXPECT_STREQ(line, "PACING wall=1.000 logic=1 iter=1 maxlogic=1 updatetime=0.2000 phase=0.500..0.500 sync=1000 slowest=12.5ms logic=10.0ms draw=2.5ms render=0.0/0.0/0.0ms present=0 busy=1%");
	EXPECT_EQ(std::strchr(line, '\n'), nullptr);
}

TEST(PacingProbe, RenderSummaryOfKnownSamples)
{
	std::vector<double> values;
	for (int i = 100; i >= 1; --i)
		values.push_back(static_cast<double>(i));
	const RenderSummary summary = RenderSamples::summarize(values);
	EXPECT_EQ(summary.count, 100u);
	EXPECT_DOUBLE_EQ(summary.minMs, 1.0);
	EXPECT_DOUBLE_EQ(summary.p50Ms, 50.0);
	EXPECT_DOUBLE_EQ(summary.p99Ms, 99.0);
	EXPECT_DOUBLE_EQ(summary.maxMs, 100.0);
}

TEST(PacingProbe, RenderSummaryOfOneSample)
{
	const RenderSummary summary = RenderSamples::summarize({7.5});
	EXPECT_EQ(summary.count, 1u);
	EXPECT_DOUBLE_EQ(summary.minMs, 7.5);
	EXPECT_DOUBLE_EQ(summary.p50Ms, 7.5);
	EXPECT_DOUBLE_EQ(summary.p99Ms, 7.5);
	EXPECT_DOUBLE_EQ(summary.maxMs, 7.5);
}

TEST(PacingProbe, EmptyRenderSecondPrintsZeros)
{
	RenderSamples samples;
	const RenderSummary summary = samples.take();
	EXPECT_EQ(summary.count, 0u);
	EXPECT_DOUBLE_EQ(summary.p50Ms, 0.0);
	EXPECT_DOUBLE_EQ(summary.p99Ms, 0.0);
	EXPECT_DOUBLE_EQ(summary.maxMs, 0.0);
}

TEST(PacingProbe, TakeClearsTheWindow)
{
	RenderSamples samples;
	samples.add(10.0);
	samples.add(30.0);
	samples.add(20.0);
	const RenderSummary first = samples.take();
	EXPECT_EQ(first.count, 3u);
	EXPECT_DOUBLE_EQ(first.p50Ms, 20.0);
	EXPECT_DOUBLE_EQ(first.maxMs, 30.0);
	EXPECT_EQ(samples.take().count, 0u);
}

TEST(PacingProbe, FormatsRenderFields)
{
	PacingProbe probe;
	probe.begin(0.0, 0);
	probe.record(iteration(1, 12.5, 10.0, 2.5, 0.2, 0.5), 1.0, 1000);
	probe.setRender(RenderSamples::summarize({150.0, 160.0, 170.0, 200.0}));
	char line[384];
	probe.format(line, sizeof(line));
	EXPECT_NE(std::strstr(line, "render=160.0/200.0/200.0ms present=4 busy=1%"), nullptr);
}
