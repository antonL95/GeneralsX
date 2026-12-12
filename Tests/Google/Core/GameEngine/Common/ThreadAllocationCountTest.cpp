#include <gtest/gtest.h>

#include <thread>

#include "Common/ThreadAllocationCount.h"

TEST(ThreadAllocationCount, EachThreadCountsItsOwnCalls)
{
	const unsigned long long before = ThreadAllocationCount::value();
	++ThreadAllocationCount::value();
	unsigned long long seenByWorker = 99;
	std::thread worker([&seenByWorker] {
		seenByWorker = ThreadAllocationCount::value();
		ThreadAllocationCount::value() += 5;
	});
	worker.join();
	EXPECT_EQ(seenByWorker, 0u);
	EXPECT_EQ(ThreadAllocationCount::value(), before + 1);
}
