#include "GameLogic/ShroudQueue.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <vector>

namespace
{

struct Objects
{
	std::map<std::uint32_t, ShroudQueue::State> states;

	ShroudQueue::State* operator()(std::uint32_t id)
	{
		const auto found = states.find(id);
		return found == states.end() ? nullptr : &found->second;
	}
};

std::vector<std::uint32_t> take(ShroudQueue& queue, Objects& objects, bool hordeToo)
{
	std::vector<std::uint32_t> taken;
	queue.take(hordeToo, objects, taken);
	std::sort(taken.begin(), taken.end());
	return taken;
}

ShroudQueue tracked()
{
	ShroudQueue queue;
	queue.track();
	return queue;
}

}

TEST(ShroudQueue, QueuesAnInvalidatedObjectOnce)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.invalidated(1, objects.states[1]);
	queue.invalidated(1, objects.states[1]);
	EXPECT_EQ(objects.states[1], ShroudQueue::State::Queued);
	EXPECT_EQ(queue.size(), 1u);
	EXPECT_EQ(take(queue, objects, false), std::vector<std::uint32_t>{1});
	EXPECT_EQ(objects.states[1], ShroudQueue::State::None);
	EXPECT_EQ(queue.size(), 0u);
}

TEST(ShroudQueue, DropsARecomputedObject)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.invalidated(1, objects.states[1]);
	queue.recomputed(objects.states[1]);
	EXPECT_TRUE(take(queue, objects, false).empty());
}

TEST(ShroudQueue, TakesAnObjectOnceAfterItWasRecomputedAndInvalidatedAgain)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.invalidated(1, objects.states[1]);
	queue.recomputed(objects.states[1]);
	queue.invalidated(1, objects.states[1]);
	EXPECT_EQ(take(queue, objects, false), std::vector<std::uint32_t>{1});
}

TEST(ShroudQueue, KeepsAParkedObjectOutUntilItIsUnparked)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.park(1, objects.states[1], false);
	queue.invalidated(1, objects.states[1]);
	EXPECT_TRUE(take(queue, objects, true).empty());
	queue.unpark(1, objects.states[1]);
	EXPECT_EQ(take(queue, objects, false), std::vector<std::uint32_t>{1});
}

TEST(ShroudQueue, ShowsAParkedHordeMemberOnlyToATakeThatWantsHordes)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.park(1, objects.states[1], true);
	EXPECT_TRUE(take(queue, objects, false).empty());
	EXPECT_EQ(take(queue, objects, true), std::vector<std::uint32_t>{1});
	EXPECT_EQ(objects.states[1], ShroudQueue::State::None);
	EXPECT_TRUE(take(queue, objects, true).empty());
}

TEST(ShroudQueue, UnparkingAnUnparkedObjectChangesNothing)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.unpark(1, objects.states[1]);
	EXPECT_EQ(objects.states[1], ShroudQueue::State::None);
	EXPECT_EQ(queue.size(), 0u);
}

TEST(ShroudQueue, DropsADestroyedObjectWhenItIsTaken)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}, {2, ShroudQueue::State::None}}};
	queue.invalidated(1, objects.states[1]);
	queue.invalidated(2, objects.states[2]);
	objects.states.erase(1);
	EXPECT_EQ(take(queue, objects, false), std::vector<std::uint32_t>{2});
}

TEST(ShroudQueue, CompactionKeepsExactlyTheLiveEntries)
{
	ShroudQueue queue = tracked();
	Objects objects;
	for (std::uint32_t id = 1; id <= 3; ++id)
		objects.states[id] = ShroudQueue::State::None;
	for (int round = 0; round < 100; ++round)
	{
		queue.invalidated(1, objects.states[1]);
		queue.recomputed(objects.states[1]);
		queue.park(2, objects.states[2], true);
		queue.unpark(2, objects.states[2]);
		queue.recomputed(objects.states[2]);
	}
	queue.invalidated(1, objects.states[1]);
	queue.park(3, objects.states[3], true);
	ASSERT_TRUE(queue.needsCompaction());
	queue.compact(objects);
	EXPECT_FALSE(queue.needsCompaction());
	EXPECT_EQ(queue.size(), 2u);
	EXPECT_EQ(take(queue, objects, true), (std::vector<std::uint32_t>{1, 3}));
}

TEST(ShroudQueue, NeverGrowsForAnUntrackedPlayer)
{
	ShroudQueue queue;
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.invalidated(1, objects.states[1]);
	queue.park(1, objects.states[1], true);
	queue.unpark(1, objects.states[1]);
	EXPECT_EQ(queue.size(), 0u);
	EXPECT_EQ(objects.states[1], ShroudQueue::State::None);
}

TEST(ShroudQueue, IsEmptyAndUntrackedAfterAReset)
{
	ShroudQueue queue = tracked();
	Objects objects{{{1, ShroudQueue::State::None}}};
	queue.invalidated(1, objects.states[1]);
	queue.reset();
	EXPECT_FALSE(queue.tracked());
	EXPECT_EQ(queue.size(), 0u);
	queue.track();
	objects.states[1] = ShroudQueue::State::None;
	queue.invalidated(1, objects.states[1]);
	EXPECT_EQ(take(queue, objects, false), std::vector<std::uint32_t>{1});
}
