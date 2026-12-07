#include <gtest/gtest.h>

#include "Common/RenderHandOverSlot.h"

#include <atomic>
#include <chrono>
#include <thread>

TEST(RenderHandOverSlotTest, WaitIdleReturnsAtOnceWhenNothingSubmitted)
{
	RenderHandOverSlot slot;
	slot.waitIdle();
	EXPECT_EQ(slot.submittedFrame(), 0u);
	EXPECT_EQ(slot.finishedFrame(), 0u);
}

TEST(RenderHandOverSlotTest, FenceWaitsForTheFrameInFlight)
{
	RenderHandOverSlot slot;
	std::atomic<bool> drawn{false};
	std::thread worker([&]
	{
		uint64_t frame = 0;
		while (slot.waitForWork(frame))
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(20));
			drawn.store(true, std::memory_order_release);
			slot.finish(frame);
		}
	});
	slot.submit(1);
	slot.waitIdle();
	EXPECT_TRUE(drawn.load(std::memory_order_acquire));
	EXPECT_EQ(slot.finishedFrame(), 1u);
	slot.stop();
	worker.join();
}

TEST(RenderHandOverSlotTest, SecondSubmitWaitsForTheFirst)
{
	RenderHandOverSlot slot;
	std::thread worker([&]
	{
		uint64_t frame = 0;
		while (slot.waitForWork(frame))
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(15));
			slot.finish(frame);
		}
	});
	slot.submit(1);
	slot.submit(2);
	EXPECT_GE(slot.finishedFrame(), 1u);
	slot.waitIdle();
	EXPECT_EQ(slot.finishedFrame(), 2u);
	slot.stop();
	worker.join();
}

TEST(RenderHandOverSlotTest, StopWakesAnIdleRenderThread)
{
	RenderHandOverSlot slot;
	std::atomic<bool> exited{false};
	std::thread worker([&]
	{
		uint64_t frame = 0;
		while (slot.waitForWork(frame))
			slot.finish(frame);
		exited.store(true, std::memory_order_release);
	});
	std::this_thread::sleep_for(std::chrono::milliseconds(10));
	slot.stop();
	worker.join();
	EXPECT_TRUE(exited.load(std::memory_order_acquire));
}

TEST(RenderHandOverSlotTest, QuiesceWhileDrawingWaitsThenStaysIdle)
{
	RenderHandOverSlot slot;
	std::atomic<int> drawCount{0};
	std::thread worker([&]
	{
		uint64_t frame = 0;
		while (slot.waitForWork(frame))
		{
			std::this_thread::sleep_for(std::chrono::milliseconds(15));
			drawCount.fetch_add(1, std::memory_order_relaxed);
			slot.finish(frame);
		}
	});
	slot.submit(1);
	slot.waitIdle();
	EXPECT_EQ(drawCount.load(std::memory_order_relaxed), 1);
	std::this_thread::sleep_for(std::chrono::milliseconds(20));
	EXPECT_EQ(drawCount.load(std::memory_order_relaxed), 1);
	slot.submit(2);
	slot.waitIdle();
	EXPECT_EQ(drawCount.load(std::memory_order_relaxed), 2);
	slot.stop();
	worker.join();
}
