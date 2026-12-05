#pragma once

#include <cstddef>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Render
{
constexpr std::size_t SnapshotRenderStates = 256;
constexpr std::size_t SnapshotStages = 8;
constexpr std::size_t SnapshotStageStates = 32;
constexpr std::size_t SnapshotSlots = SnapshotRenderStates + SnapshotStages * SnapshotStageStates;
constexpr std::uint32_t SnapshotUnknownValue = 0x12345678u;
constexpr std::uint32_t NoSnapshot = 0xffffffffu;

struct StateBlock
{
	std::uint32_t render[SnapshotRenderStates] = {};
	std::uint32_t stage[SnapshotStages][SnapshotStageStates] = {};
};

constexpr std::size_t Render_State_Slot(std::size_t state)
{
	return state;
}

constexpr std::size_t Stage_State_Slot(std::size_t stage, std::size_t state)
{
	return SnapshotRenderStates + stage * SnapshotStageStates + state;
}

std::uint32_t Slot_Value(const StateBlock &block, std::size_t slot);
std::uint64_t Slot_Term(std::size_t slot, std::uint32_t value);
std::uint64_t Block_Hash(const StateBlock &block);
bool Same_Block(const StateBlock &a, const StateBlock &b);

struct SnapshotFrameStats
{
	std::uint32_t draws = 0;
	std::uint32_t dirty = 0;
	std::uint32_t distinct = 0;
};

class StateSnapshots
{
public:
	void Reset(const StateBlock &live);
	void Changed(std::size_t slot, std::uint32_t oldValue, std::uint32_t newValue);
	std::uint32_t Capture(const StateBlock &live);
	void Begin_Frame();

	const StateBlock &Block(std::uint32_t id) const { return blocks[id]; }
	std::uint64_t Hash() const { return hash; }
	std::size_t Distinct() const { return blocks.size(); }
	const SnapshotFrameStats &Frame_Stats() const { return stats; }

private:
	std::uint64_t hash = 0;
	bool dirty = true;
	std::uint32_t last = NoSnapshot;
	std::vector<StateBlock> blocks;
	std::unordered_multimap<std::uint64_t, std::uint32_t> byHash;
	SnapshotFrameStats stats;
};
}
