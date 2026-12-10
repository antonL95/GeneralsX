#include "PreRTS.h"

#include "GameLogic/TargetScanPrefetch.h"

#include "Common/JobPool.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicPhase.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RetailLogicBenchmark.h"
#include "GameLogic/TargetScanSlot.h"

#include <algorithm>
#include <array>
#include <vector>

namespace
{
constexpr std::size_t kInitialArenaCapacity = 1u << 16;
constexpr std::size_t kGrain = 8;

struct Prediction
{
	Real range = 0.0f;
	UnsignedInt lastFrame = 0;
	UnsignedInt period = 0;
	Int task = -1;
	Bool active = FALSE;
};

struct Task
{
	const Object *me = nullptr;
	Real range = 0.0f;
	TargetScanSlot slot;
	TargetScanKey key;
	PartitionScanCandidates found{nullptr, 0};
	Bool complete = FALSE;
	Bool taken = FALSE;
};

struct Scratch
{
	std::vector<PartitionScanCandidate> arena;
	std::vector<std::uint32_t> visited;
	std::uint32_t stamp = 0;
};

struct State
{
	std::vector<Prediction> predictions;
	std::vector<Task> tasks;
	std::array<Scratch, LogicPhase::kMaxSlots> scratch;
	std::size_t arenaCapacity = kInitialArenaCapacity;
	UnsignedInt frame = 0;
	UnsignedInt hits = 0;
	UnsignedInt stale = 0;
	UnsignedInt unpredicted = 0;
};

State &state()
{
	static State instance;
	return instance;
}

void collect(Task &task, std::uint32_t serial)
{
	Scratch &scratch = state().scratch[JobPool::slot()];
	const std::size_t begin = scratch.arena.size();
	task.complete = ThePartitionManager->collectScanCandidates(task.me, task.range,
		scratch.arena, scratch.visited, ++scratch.stamp);
	task.found = PartitionScanCandidates{scratch.arena.data() + begin, static_cast<Int>(scratch.arena.size() - begin)};
	if (task.complete)
		task.slot.fill(task.key, ThePartitionManager->scanCellBox(task.key), serial);
}

void predictTasks(UnsignedInt frame)
{
	State &s = state();
	for (std::size_t id = 0; id < s.predictions.size(); ++id)
	{
		Prediction &prediction = s.predictions[id];
		prediction.task = -1;
		if (!prediction.active || frame < prediction.lastFrame + prediction.period)
			continue;
		const Object *me = TheGameLogic->findObjectByID(static_cast<ObjectID>(id));
		if (me == nullptr || me->isEffectivelyDead())
		{
			prediction.active = FALSE;
			continue;
		}
		prediction.task = static_cast<Int>(s.tasks.size());
		Task &task = s.tasks.emplace_back();
		task.me = me;
		task.range = prediction.range;
		task.key = ThePartitionManager->scanKey(*me, prediction.range);
	}
}

void prepareScratch()
{
	State &s = state();
	const std::size_t ids = static_cast<std::size_t>(TheGameLogic->getObjectIDCounter()) + 1;
	for (Scratch &scratch : s.scratch)
	{
		scratch.arena.clear();
		scratch.arena.reserve(s.arenaCapacity);
		if (scratch.visited.size() < ids)
			scratch.visited.resize(ids + ids / 2, 0u);
	}
}

void growArenas()
{
	State &s = state();
	std::size_t collected = 0;
	Bool overflowed = FALSE;
	for (const Task &task : s.tasks)
	{
		collected += static_cast<std::size_t>(task.found.count);
		overflowed = overflowed || !task.complete;
	}
	if (overflowed || collected * 2 > s.arenaCapacity)
		s.arenaCapacity = std::max(s.arenaCapacity, collected) * 2;
}
}

void TargetScanPrefetch::reset()
{
	State &s = state();
	s.predictions = {};
	s.tasks = {};
	s.scratch = {};
	s.arenaCapacity = kInitialArenaCapacity;
	s.frame = 0;
}

void TargetScanPrefetch::run(UnsignedInt frame)
{
	State &s = state();
	s.tasks.clear();
	s.frame = frame;
	s.hits = s.stale = s.unpredicted = 0;
	if (LogicPhase::serial(LogicPhase::Phase::Prefetch))
		return;

	predictTasks(frame);
	if (s.tasks.empty())
		return;
	prepareScratch();
	const std::uint32_t serial = ThePartitionManager->cellVersions().serial();
	LogicPhase::parallelFor(s.tasks.size(), kGrain, [&s, serial](std::size_t begin, std::size_t end)
	{
		for (std::size_t i = begin; i < end; ++i)
			collect(s.tasks[i], serial);
	});
	growArenas();
}

const PartitionScanCandidates *TargetScanPrefetch::take(const Object &me, Real range)
{
	State &s = state();
	if (LogicPhase::serial(LogicPhase::Phase::Prefetch))
		return nullptr;

	const std::size_t id = static_cast<std::size_t>(me.getID());
	if (id >= s.predictions.size())
		s.predictions.resize(id + id / 2 + 1);
	Prediction &prediction = s.predictions[id];
	const UnsignedInt now = TheGameLogic->getFrame();
	if (prediction.active && now > prediction.lastFrame)
		prediction.period = now - prediction.lastFrame;
	else if (!prediction.active)
		prediction.period = 1;
	prediction.active = TRUE;
	prediction.lastFrame = now;
	prediction.range = range;

	if (prediction.task < 0 || now != s.frame)
	{
		++s.unpredicted;
		return nullptr;
	}
	Task &task = s.tasks[prediction.task];
	task.taken = TRUE;
	if (!task.slot.usableFor(ThePartitionManager->scanKey(me, range), ThePartitionManager->cellVersions()))
	{
		++s.stale;
		return nullptr;
	}
	++s.hits;
	return &task.found;
}

void TargetScanPrefetch::endStep()
{
	State &s = state();
	for (Prediction &prediction : s.predictions)
	{
		if (prediction.task >= 0 && !s.tasks[prediction.task].taken)
			prediction.active = FALSE;
		prediction.task = -1;
	}
	if (RetailLogicBenchmark::enabled() && !s.tasks.empty())
		fprintf(stderr, "PREFETCH frame=%u hits=%u stale=%u unpredicted=%u\n", s.frame, s.hits, s.stale, s.unpredicted);
	s.tasks.clear();
}
