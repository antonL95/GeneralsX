#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <unordered_set>

struct RenderStats
{
	std::atomic<std::uint64_t> sortedPolygons{0};
	std::atomic<std::uint64_t> sortCalls{0};
	std::atomic<std::uint64_t> treeRebuilds{0};
	std::atomic<std::uint64_t> treePushUpdates{0};
	std::atomic<std::uint64_t> treeCullPasses{0};
	std::atomic<std::uint64_t> waterMirrors{0};
	std::atomic<std::uint64_t> waterMirrorSkips{0};
	std::atomic<std::uint64_t> waterMirrorReuses{0};
	std::atomic<std::uint64_t> mirrorObjects{0};
	std::atomic<std::uint64_t> legacyDraws{0};
	std::atomic<std::uint64_t> runDraws{0};
	std::atomic<std::uint64_t> runCalls{0};
	std::atomic<std::uint64_t> runMerged{0};
	std::atomic<std::uint64_t> meshDraws{0};
	std::atomic<std::uint64_t> meshKeys{0};
	std::atomic<std::uint64_t> allocations{0};
	std::atomic<std::uint64_t> frames{0};
	std::atomic<bool> keysEnabled{false};

	void noteMeshDraw(std::uint64_t key)
	{
		add(meshDraws);
		std::lock_guard<std::mutex> lock(m_keyMutex);
		m_frameKeys.insert(key);
	}

	void endFrame(std::uint64_t frameAllocations = 0)
	{
		add(allocations, frameAllocations);
		std::lock_guard<std::mutex> lock(m_keyMutex);
		add(meshKeys, m_frameKeys.size());
		add(frames);
		m_frameKeys.clear();
	}

	static std::uint64_t combine(std::uint64_t seed, std::uint64_t value)
	{
		return seed ^ (value + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2));
	}

	static RenderStats &instance()
	{
		static RenderStats stats;
		return stats;
	}

	static void add(std::atomic<std::uint64_t> &counter, std::uint64_t amount = 1)
	{
		counter.fetch_add(amount, std::memory_order_relaxed);
	}

private:
	std::mutex m_keyMutex;
	std::unordered_set<std::uint64_t> m_frameKeys;
};
