#include <gtest/gtest.h>

#include "Common/ClientJobs.h"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <utility>
#include <vector>

namespace
{
const unsigned WorkerCounts[] = {0, 1, 2, 8};

std::uint32_t xorshift(std::uint32_t &state)
{
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return state;
}
}

TEST(ClientJobsTest, EveryIndexOnceAtAnyWorkerCount)
{
	for (unsigned workers : WorkerCounts)
	{
		ClientJobs jobs(workers);
		EXPECT_EQ(jobs.workers(), workers);
		std::vector<std::atomic<int>> hits(1000);
		jobs.parallelFor(hits.size(), 7, [&](std::size_t begin, std::size_t end)
		{
			for (std::size_t i = begin; i < end; ++i)
				hits[i].fetch_add(1);
		});
		for (std::size_t i = 0; i < hits.size(); ++i)
			EXPECT_EQ(hits[i].load(), 1) << "workers " << workers << " index " << i;
	}
}

TEST(ClientJobsTest, ChunkBoundariesIndependentOfWorkers)
{
	std::vector<std::pair<std::size_t, std::size_t>> expected;
	for (unsigned workers : WorkerCounts)
	{
		ClientJobs jobs(workers);
		std::mutex lock;
		std::vector<std::pair<std::size_t, std::size_t>> chunks;
		jobs.parallelFor(1000, 7, [&](std::size_t begin, std::size_t end)
		{
			std::lock_guard<std::mutex> guard(lock);
			chunks.emplace_back(begin, end);
		});
		std::sort(chunks.begin(), chunks.end());
		if (expected.empty())
			expected = chunks;
		EXPECT_EQ(chunks, expected) << "workers " << workers;
	}
	ASSERT_EQ(expected.size(), 143u);
	EXPECT_EQ(expected.back(), std::make_pair(std::size_t(994), std::size_t(1000)));
}

TEST(ClientJobsTest, OutputIdenticalAtAnyWorkerCount)
{
	std::vector<std::uint32_t> expected;
	for (unsigned workers : WorkerCounts)
	{
		ClientJobs jobs(workers);
		std::vector<std::uint32_t> out(5000);
		jobs.parallelFor(out.size(), 13, [&](std::size_t begin, std::size_t end)
		{
			std::uint32_t state = static_cast<std::uint32_t>(begin) * 2654435761u + 1u;
			for (std::size_t i = begin; i < end; ++i)
				out[i] = xorshift(state) ^ static_cast<std::uint32_t>(i);
		});
		if (expected.empty())
			expected = out;
		EXPECT_EQ(std::memcmp(out.data(), expected.data(), out.size() * sizeof(out[0])), 0) << "workers " << workers;
	}
}

TEST(ClientJobsTest, ZeroCountReturns)
{
	for (unsigned workers : WorkerCounts)
	{
		ClientJobs jobs(workers);
		bool called = false;
		jobs.parallelFor(0, 4, [&](std::size_t, std::size_t) { called = true; });
		EXPECT_FALSE(called);
	}
}

TEST(ClientJobsTest, NestedCallRunsSerially)
{
	for (unsigned workers : WorkerCounts)
	{
		ClientJobs jobs(workers);
		std::vector<std::atomic<int>> hits(64 * 50);
		jobs.parallelFor(64, 1, [&](std::size_t begin, std::size_t end)
		{
			for (std::size_t outer = begin; outer < end; ++outer)
				jobs.parallelFor(50, 3, [&](std::size_t innerBegin, std::size_t innerEnd)
				{
					for (std::size_t inner = innerBegin; inner < innerEnd; ++inner)
						hits[outer * 50 + inner].fetch_add(1);
				});
		});
		for (std::size_t i = 0; i < hits.size(); ++i)
			EXPECT_EQ(hits[i].load(), 1) << "workers " << workers << " index " << i;
	}
}
