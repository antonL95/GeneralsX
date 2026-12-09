#include "GameLogic/SleepyUpdateHeap.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

namespace
{

struct FakeModule
{
	std::uint32_t priority = 0;
	std::uint32_t object = 0;
	std::uint32_t tag = 0;
	int referenceIndex = -1;
	int heapIndex = -1;
};

int g_moves = 0;

struct FakeHooks
{
	static void setIndex(FakeModule* m, int i) { m->heapIndex = i; }
	static void moved() { ++g_moves; }
};

using Heap = SleepyUpdateHeap<FakeModule*, FakeHooks>;

SleepyUpdateKey keyOf(const FakeModule* m) { return SleepyUpdateKey{m->priority, m->object, m->tag}; }

class ReferenceHeap
{
public:
	explicit ReferenceHeap(bool tieBreak) : m_tieBreak(tieBreak) {}

	std::vector<FakeModule*> items;
	int swaps = 0;

	bool lower(const FakeModule* a, const FakeModule* b) const
	{
		if (a->priority == b->priority && m_tieBreak)
		{
			if (a->object != b->object)
				return a->object > b->object;
			return a->tag > b->tag;
		}
		return a->priority > b->priority;
	}

	int up(int i)
	{
		int parent = ((i + 1) >> 1) - 1;
		while (parent >= 0 && lower(items[parent], items[i]))
		{
			std::swap(items[parent], items[i]);
			items[i]->referenceIndex = i;
			items[parent]->referenceIndex = parent;
			++swaps;
			i = parent;
			parent = ((parent + 1) >> 1) - 1;
		}
		return i;
	}

	int down(int i)
	{
		const int sz = static_cast<int>(items.size());
		int child = (i << 1) + 1;
		while (child < sz)
		{
			if (child < sz - 1 && lower(items[child], items[child + 1]))
				++child;
			if (!lower(items[i], items[child]))
				break;
			std::swap(items[child], items[i]);
			items[i]->referenceIndex = i;
			items[child]->referenceIndex = child;
			++swaps;
			i = child;
			child = (i << 1) + 1;
		}
		return i;
	}

	void rebalance(int i) { down(up(i)); }

	void push(FakeModule* m)
	{
		items.push_back(m);
		m->referenceIndex = static_cast<int>(items.size()) - 1;
		up(m->referenceIndex);
	}

	void erase(int i)
	{
		items[i]->referenceIndex = -1;
		const int last = static_cast<int>(items.size()) - 1;
		if (i < last)
		{
			items[i] = items[last];
			items[i]->referenceIndex = i;
			items.pop_back();
			rebalance(i);
		}
		else
		{
			items.pop_back();
		}
	}

	void popTop()
	{
		const int sz = static_cast<int>(items.size());
		items[0]->referenceIndex = -1;
		if (sz > 1)
		{
			items[0] = items[sz - 1];
			items[0]->referenceIndex = 0;
			items.pop_back();
			down(0);
		}
		else
		{
			items.pop_back();
		}
	}

	void remake()
	{
		int parent = static_cast<int>(items.size()) / 2;
		while (true)
		{
			down(parent);
			if (parent == 0)
				break;
			--parent;
		}
	}

private:
	bool m_tieBreak;
};

void expectSameLayout(const ReferenceHeap& reference, const Heap& heap, int step)
{
	ASSERT_EQ(reference.items.size(), heap.size()) << "step " << step;
	for (std::size_t i = 0; i < heap.size(); ++i)
	{
		ASSERT_EQ(reference.items[i], heap.item(static_cast<int>(i))) << "step " << step << " slot " << i;
		ASSERT_EQ(reference.items[i]->referenceIndex, static_cast<int>(i)) << "step " << step;
		ASSERT_EQ(reference.items[i]->heapIndex, static_cast<int>(i)) << "step " << step;
		const SleepyUpdateKey k = heap.key(static_cast<int>(i));
		ASSERT_EQ(k.priority, reference.items[i]->priority) << "step " << step;
		ASSERT_EQ(k.object, reference.items[i]->object) << "step " << step;
		ASSERT_EQ(k.tag, reference.items[i]->tag) << "step " << step;
	}
}

void runSchedule(bool tieBreak, std::uint32_t seed, int operations, std::uint32_t frameSpread)
{
	std::mt19937 rng(seed);
	std::vector<std::unique_ptr<FakeModule>> pool;
	ReferenceHeap reference(tieBreak);
	Heap heap;
	heap.setTieBreak(tieBreak);
	g_moves = 0;
	std::uint32_t now = 1;
	std::vector<FakeModule*> updateOrderReference;
	std::vector<FakeModule*> updateOrderHeap;

	auto newModule = [&]() {
		auto m = std::make_unique<FakeModule>();
		m->object = 1 + rng() % 64;
		m->tag = 1 + rng() % 4;
		m->priority = ((now + rng() % frameSpread) << 2) | (rng() % 3);
		pool.push_back(std::move(m));
		return pool.back().get();
	};

	for (int step = 0; step < operations; ++step)
	{
		const std::uint32_t op = rng() % 100;
		if (op < 30 || reference.items.empty())
		{
			FakeModule* m = newModule();
			reference.push(m);
			heap.push(m, keyOf(m));
		}
		else if (op < 45)
		{
			const int i = static_cast<int>(rng() % reference.items.size());
			FakeModule* m = reference.items[i];
			m->priority = ((now + rng() % frameSpread) << 2) | (m->priority & 3);
			reference.rebalance(i);
			heap.setPriority(m->heapIndex, m->priority);
			heap.rebalance(m->heapIndex);
		}
		else if (op < 55)
		{
			const int i = static_cast<int>(rng() % reference.items.size());
			FakeModule* m = reference.items[i];
			reference.erase(m->referenceIndex);
			heap.erase(m->heapIndex);
		}
		else if (op < 60)
		{
			reference.popTop();
			heap.popTop();
		}
		else if (op < 62)
		{
			const int i = static_cast<int>(rng() % reference.items.size());
			FakeModule* m = reference.items[i];
			m->priority = (now << 2) | (m->priority & 3);
			heap.setPriority(m->heapIndex, m->priority);
		}
		else if (op < 63)
		{
			reference.remake();
			heap.remake();
		}
		else
		{
			++now;
			while (!reference.items.empty() && (reference.items[0]->priority >> 2) <= now)
			{
				FakeModule* r = reference.items[0];
				FakeModule* h = heap.top();
				updateOrderReference.push_back(r);
				updateOrderHeap.push_back(h);
				ASSERT_EQ(r, h) << "step " << step;
				const std::uint32_t sleep = 1 + rng() % frameSpread;
				r->priority = ((now + sleep) << 2) | (r->priority & 3);
				reference.rebalance(r->referenceIndex);
				heap.setPriority(h->heapIndex, h->priority);
				heap.rebalance(h->heapIndex);
			}
		}
		expectSameLayout(reference, heap, step);
		if (::testing::Test::HasFatalFailure())
			return;
	}
	EXPECT_EQ(updateOrderReference, updateOrderHeap);
	EXPECT_EQ(reference.swaps, g_moves);
	EXPECT_GT(updateOrderHeap.size(), 1000u);
}

}

TEST(SleepyHeapOrder, MatchesReferenceOnRandomSchedule)
{
	runSchedule(true, 12345u, 10000, 6);
}

TEST(SleepyHeapOrder, MatchesReferenceWithoutTieBreak)
{
	runSchedule(false, 777u, 10000, 6);
}

TEST(SleepyHeapOrder, MatchesReferenceAcrossSeedsAndSpreads)
{
	for (std::uint32_t seed = 1; seed <= 20; ++seed)
	{
		runSchedule(seed % 2 == 0, seed, 4000, 1 + seed % 30);
		if (::testing::Test::HasFatalFailure())
			return;
	}
}

TEST(SleepyHeapOrder, RemakeOfEmptyHeapIsEmpty)
{
	Heap heap;
	heap.remake();
	EXPECT_TRUE(heap.empty());
}
