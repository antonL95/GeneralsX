#pragma once

#include <atomic>
#include <cstdint>

struct RenderStats
{
	std::atomic<std::uint64_t> sortedPolygons{0};
	std::atomic<std::uint64_t> sortCalls{0};
	std::atomic<std::uint64_t> treeRebuilds{0};
	std::atomic<std::uint64_t> treePushUpdates{0};

	static RenderStats &instance()
	{
		static RenderStats stats;
		return stats;
	}

	static void add(std::atomic<std::uint64_t> &counter, std::uint64_t amount = 1)
	{
		counter.fetch_add(amount, std::memory_order_relaxed);
	}
};
