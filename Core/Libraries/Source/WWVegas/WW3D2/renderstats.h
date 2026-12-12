#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <vector>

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
	std::atomic<std::uint64_t> terrainNormals{0};
	std::atomic<std::uint64_t> posesInline{0};
	std::atomic<std::uint64_t> posesPrepared{0};
	std::array<std::atomic<std::uint64_t>, 8> poseJobs{};
	std::atomic<std::uint64_t> verticesInline{0};
	std::atomic<std::uint64_t> verticesPrepared{0};
	std::atomic<std::uint64_t> shadowInstances{0};
	std::atomic<std::uint64_t> shadowDraws{0};
	std::atomic<std::uint64_t> shadowDynamic{0};
	std::atomic<std::uint64_t> shadowRefusals{0};
	std::atomic<std::uint64_t> shadowNanoseconds{0};
	std::atomic<double> gpuMilliseconds{0};
	std::atomic<std::uint64_t> allocations{0};
	std::atomic<std::uint64_t> frames{0};
	std::atomic<bool> keysEnabled{false};

	void noteMeshDraw(std::uint64_t key)
	{
		add(meshDraws);
		std::lock_guard<std::mutex> lock(m_keyMutex);
		insertKey(key);
	}

	void endFrame(std::uint64_t frameAllocations = 0)
	{
		add(allocations, frameAllocations);
		std::lock_guard<std::mutex> lock(m_keyMutex);
		add(meshKeys, m_keyCount);
		add(frames);
		std::fill(m_slots.begin(), m_slots.end(), 0);
		m_keyCount = 0;
		m_zeroSeen = false;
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
	std::vector<std::uint64_t> m_slots = std::vector<std::uint64_t>(1024, 0);
	std::size_t m_keyCount = 0;
	bool m_zeroSeen = false;

	void insertKey(std::uint64_t key)
	{
		if (key == 0)
		{
			if (!m_zeroSeen)
				++m_keyCount;
			m_zeroSeen = true;
			return;
		}
		if ((m_keyCount + 1) * 2 > m_slots.size())
			grow();
		const std::size_t mask = m_slots.size() - 1;
		for (std::size_t index = static_cast<std::size_t>(key * 0x9e3779b97f4a7c15ull >> 32) & mask;; index = (index + 1) & mask)
		{
			if (m_slots[index] == key)
				return;
			if (m_slots[index] == 0)
			{
				m_slots[index] = key;
				++m_keyCount;
				return;
			}
		}
	}

	void grow()
	{
		std::vector<std::uint64_t> old(m_slots.size() * 2, 0);
		old.swap(m_slots);
		const std::size_t mask = m_slots.size() - 1;
		for (const std::uint64_t key : old)
		{
			if (key == 0)
				continue;
			std::size_t index = static_cast<std::size_t>(key * 0x9e3779b97f4a7c15ull >> 32) & mask;
			while (m_slots[index] != 0)
				index = (index + 1) & mask;
			m_slots[index] = key;
		}
	}
};
