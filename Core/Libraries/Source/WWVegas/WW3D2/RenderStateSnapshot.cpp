#include "RenderStateSnapshot.h"

namespace Render
{
std::optional<std::uint32_t> StateBlock::Value(std::size_t slot) const
{
	if (known[slot])
		return values[slot];
	return std::nullopt;
}

void StateBlock::Set(std::size_t slot, std::optional<std::uint32_t> value)
{
	const std::uint32_t stored = value.value_or(0);
	if (values[slot] != stored || known[slot] != value.has_value())
		version = s_versions.fetch_add(1, std::memory_order_relaxed) + 1;
	values[slot] = stored;
	known[slot] = value.has_value();
}

static std::uint64_t Slot_Term(std::size_t slot, std::optional<std::uint32_t> value)
{
	const std::uint64_t slotAndValidity = static_cast<std::uint64_t>(slot) * 2 + value.has_value();
	std::uint64_t z = (slotAndValidity << 32) | value.value_or(0);
	z += 0x9e3779b97f4a7c15ull;
	z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
	z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
	return z ^ (z >> 31);
}

std::uint64_t Block_Hash(const StateBlock &block)
{
	std::uint64_t result = 0;
	for (std::size_t slot = 0; slot < SnapshotSlots; ++slot)
		result ^= Slot_Term(slot, block.Value(slot));
	return result;
}

void StateSnapshots::Reset(const StateBlock &live)
{
	hash = Block_Hash(live);
	dirty = true;
}

void StateSnapshots::Discard_Live(StateBlock &live, bool deviceReset)
{
	const auto fogStart = live.Value(SnapshotFogStart);
	const auto fogEnd = live.Value(SnapshotFogEnd);
	std::array<std::optional<std::uint32_t>, SnapshotStages> maxAnisotropy{};
	for (std::size_t stage = 0; stage < SnapshotStages; ++stage)
		maxAnisotropy[stage] = live.Value(Stage_State_Slot(stage, SnapshotMaxAnisotropy));
	live = {};
	if (deviceReset)
		Begin_Frame();
	else
	{
		live.Set(SnapshotFogStart, fogStart);
		live.Set(SnapshotFogEnd, fogEnd);
		for (std::size_t stage = 0; stage < SnapshotStages; ++stage)
			live.Set(Stage_State_Slot(stage, SnapshotMaxAnisotropy), maxAnisotropy[stage]);
	}
	Reset(live);
}

void StateSnapshots::Changed(std::size_t slot, std::optional<std::uint32_t> oldValue, std::optional<std::uint32_t> newValue)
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
		if (blocks[it->second] == live)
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
