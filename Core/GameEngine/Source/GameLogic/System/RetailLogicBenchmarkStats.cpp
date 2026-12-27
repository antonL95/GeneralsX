#include "GameLogic/RetailLogicBenchmarkStats.h"

#include <algorithm>

namespace RetailLogicBenchmark
{
StatsSummary summarize(std::vector<std::uint64_t> values)
{
	StatsSummary summary;
	const std::size_t n = values.size();
	if (n == 0)
		return summary;
	std::sort(values.begin(), values.end());
	const std::size_t mid = n / 2;
	summary.median = n % 2 == 1
		? static_cast<double>(values[mid])
		: (static_cast<double>(values[mid - 1]) + static_cast<double>(values[mid])) / 2.0;
	const std::size_t rank = (n * 99 + 99) / 100;
	summary.p99 = static_cast<double>(values[std::min(n, std::max<std::size_t>(rank, 1)) - 1]);
	summary.max = static_cast<double>(values.back());
	double sum = 0.0;
	for (const std::uint64_t value : values)
		sum += static_cast<double>(value);
	summary.mean = sum / static_cast<double>(n);
	return summary;
}

const char* counterName(Counter counter)
{
	static constexpr std::array<const char*, kCounterCount> names = {
		"cell_updates",
		"candidate_pairs",
		"touching_pairs",
		"collide_calls",
		"range_queries",
		"range_results",
		"closest_queries",
		"closest_cells",
		"closest_tests",
		"sleepy_updates",
		"heap_swaps",
		"path_requests",
		"path_cells",
		"power_scan_walks",
		"power_scan_objects",
		"power_scan_queries",
		"power_scan_candidates",
	};
	const std::size_t index = static_cast<std::size_t>(counter);
	return index < names.size() ? names[index] : "unknown";
}
}
