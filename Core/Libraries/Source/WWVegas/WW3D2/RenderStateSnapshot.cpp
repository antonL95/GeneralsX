#include "RenderStateSnapshot.h"

#include <cstring>

namespace Render
{
std::uint32_t Slot_Value(const StateBlock &block, std::size_t slot)
{
	if (slot < SnapshotRenderStates)
		return block.render[slot];
	const std::size_t index = slot - SnapshotRenderStates;
	return block.stage[index / SnapshotStageStates][index % SnapshotStageStates];
}

std::uint64_t Slot_Term(std::size_t slot, std::uint32_t value)
{
	std::uint64_t z = (static_cast<std::uint64_t>(slot) << 32) | value;
	z += 0x9e3779b97f4a7c15ull;
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
	return z ^ (z >> 31);
}

std::uint64_t Block_Hash(const StateBlock &block)
{
	std::uint64_t result = 0;
	for (std::size_t slot = 0; slot < SnapshotSlots; ++slot)
		result ^= Slot_Term(slot, Slot_Value(block, slot));
	return result;
}

bool Same_Block(const StateBlock &a, const StateBlock &b)
{
	return std::memcmp(&a, &b, sizeof(StateBlock)) == 0;
}

void StateSnapshots::Reset(const StateBlock &live)
{
	hash = Block_Hash(live);
	dirty = true;
}

void StateSnapshots::Changed(std::size_t slot, std::uint32_t oldValue, std::uint32_t newValue)
{
	hash ^= Slot_Term(slot, oldValue) ^ Slot_Term(slot, newValue);
	dirty = true;
}

std::uint32_t StateSnapshots::Capture(const StateBlock &live)
{
	++stats.draws;
	if (!dirty && last != NoSnapshot)
		return last;
	++stats.dirty;
	dirty = false;
	const auto range = byHash.equal_range(hash);
	for (auto it = range.first; it != range.second; ++it)
	{
		if (Same_Block(blocks[it->second], live))
		{
			last = it->second;
			return last;
		}
	}
	last = static_cast<std::uint32_t>(blocks.size());
	blocks.push_back(live);
	byHash.emplace(hash, last);
	stats.distinct = static_cast<std::uint32_t>(blocks.size());
	return last;
}

void StateSnapshots::Begin_Frame()
{
	blocks.clear();
	byHash.clear();
	last = NoSnapshot;
	dirty = true;
	stats = {};
}
}
