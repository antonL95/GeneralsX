#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace RetailLogicBenchmark
{
enum class Counter : std::uint8_t
{
	CellUpdates,
	CandidatePairs,
	TouchingPairs,
	CollideCalls,
	RangeQueries,
	RangeResults,
	ClosestQueries,
	ClosestCells,
	ClosestTests,
	SleepyUpdates,
	HeapRebalances,
	PathRequests,
	PathCells,
	PowerScanWalks,
	PowerScanObjects,
	PowerScanQueries,
	PowerScanCandidates,
	Count
};

constexpr std::size_t kCounterCount = static_cast<std::size_t>(Counter::Count);

using CounterArray = std::array<std::uint64_t, kCounterCount>;

struct StepSample
{
	std::uint64_t wallNs = 0;
	std::uint64_t threadCpuNs = 0;
	CounterArray counts = {};
};

struct StatsSummary
{
	double median = 0.0;
	double p99 = 0.0;
	double max = 0.0;
	double mean = 0.0;
};

StatsSummary summarize(std::vector<std::uint64_t> values);

const char* counterName(Counter counter);
}
