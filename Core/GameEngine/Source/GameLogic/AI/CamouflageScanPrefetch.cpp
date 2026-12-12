#include "PreRTS.h"

#include "GameLogic/CamouflageScanPrefetch.h"

#include "Common/JobPool.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicPhase.h"
#include "GameLogic/Module/RetailDetectionModules.h"
#include "GameLogic/Module/RotwkPowerState.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"

#include <algorithm>
#include <array>
#include <vector>

namespace
{
constexpr std::size_t kInitialArenaCapacity = 1u << 14;
constexpr std::size_t kGrain = 4;

struct Task
{
	const Object *observer = nullptr;
	Real range = 0.0f;
	Object *const *first = nullptr;
	std::size_t count = 0;
	Bool complete = FALSE;
};

struct Scratch
{
	std::vector<PartitionScanCandidate> walked;
	std::vector<Object *> arena;
	std::vector<std::uint32_t> visited;
	std::uint32_t stamp = 0;
};

struct State
{
	std::vector<Task> tasks;
	std::array<Scratch, LogicPhase::kMaxSlots> scratch;
	std::size_t arenaCapacity = kInitialArenaCapacity;
};

State &state()
{
	static State instance;
	return instance;
}

void collect(Task &task)
{
	Scratch &scratch = state().scratch[JobPool::slot()];
	const Real searchRange = RetailDetection::camouflageSearchRange(task.range);
	scratch.walked.clear();
	task.complete = ThePartitionManager->collectScanCandidates(task.observer, searchRange,
		scratch.walked, scratch.visited, ++scratch.stamp);

	const std::size_t begin = scratch.arena.size();
	for (const PartitionScanCandidate &candidate : scratch.walked)
	{
		if (!RetailDetection::withinCamouflageReach(task.observer, candidate.object, task.range) ||
			!(ThePartitionManager->getDistanceSquared(task.observer, candidate.object, FROM_BOUNDINGSPHERE_3D) < searchRange * searchRange))
			continue;
		if (scratch.arena.size() == scratch.arena.capacity())
		{
			task.complete = FALSE;
			break;
		}
		scratch.arena.push_back(candidate.object);
	}
	task.first = scratch.arena.data() + begin;
	task.count = scratch.arena.size() - begin;
}

void prepareScratch()
{
	State &s = state();
	const std::size_t ids = static_cast<std::size_t>(TheGameLogic->getObjectIDCounter()) + 1;
	for (Scratch &scratch : s.scratch)
	{
		scratch.arena.clear();
		scratch.arena.reserve(s.arenaCapacity);
		scratch.walked.reserve(ids);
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
		collected += task.count;
		overflowed = overflowed || !task.complete;
	}
	if (overflowed || collected * 2 > s.arenaCapacity)
		s.arenaCapacity = std::max(s.arenaCapacity, collected) * 2;
}
}

void CamouflageScanPrefetch::run(Object *firstObject)
{
	State &s = state();
	s.tasks.clear();
	for (Object *object = firstObject; object; object = object->getNextObject())
	{
		RotwkPowerState *power = object->findRotwkPowerState();
		if (power == nullptr)
			continue;
		power->camouflageScanTask = -1;
		if (power->camouflageScanRange <= 0.0f || object->isEffectivelyDead())
			continue;
		power->camouflageScanTask = static_cast<Int>(s.tasks.size());
		Task &task = s.tasks.emplace_back();
		task.observer = object;
		task.range = power->camouflageScanRange;
	}
	if (s.tasks.empty())
		return;
	prepareScratch();
	LogicPhase::parallelFor(s.tasks.size(), kGrain, [&s](std::size_t begin, std::size_t end)
	{
		for (std::size_t i = begin; i < end; ++i)
			collect(s.tasks[i]);
	});
	growArenas();
}

Bool CamouflageScanPrefetch::hasObserver(const Object &observer, Int index, Real range, Bool friendliesOnly, const SpecialPowerObjectFilter *filter)
{
	State &s = state();
	const Task *task = index >= 0 && static_cast<std::size_t>(index) < s.tasks.size() ? &s.tasks[index] : nullptr;
	if (task == nullptr || task->observer != &observer || task->range != range || !task->complete)
		return RetailDetection::hasCamouflageObserver(&observer, range, friendliesOnly, filter);

	const Bool found = std::any_of(task->first, task->first + task->count, [&](const Object *other)
	{
		return RetailDetection::isCamouflageObserver(&observer, other, friendliesOnly, filter);
	});
	if (LogicPhase::verify() && found != RetailDetection::hasCamouflageObserver(&observer, range, friendliesOnly, filter))
	{
		fprintf(stderr, "LOGIC VERIFY MISMATCH camouflage frame=%u object=%u prefetched=%d\n",
			TheGameLogic->getFrame(), static_cast<unsigned>(observer.getID()), static_cast<Int>(found));
		fflush(stderr);
		RELEASE_CRASH("LOGIC VERIFY MISMATCH camouflage");
	}
	return found;
}

void CamouflageScanPrefetch::endStep()
{
	state().tasks.clear();
}
