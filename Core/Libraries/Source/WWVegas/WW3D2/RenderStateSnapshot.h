#pragma once

#include <array>
#include <atomic>
#include <bitset>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <vector>

namespace Render
{
constexpr std::size_t SnapshotRenderStates = 256;
constexpr std::size_t SnapshotStages = 8;
constexpr std::size_t SnapshotStageStates = 32;
constexpr std::size_t SnapshotSlots = SnapshotRenderStates + SnapshotStages * SnapshotStageStates;
constexpr std::size_t SnapshotFogStart = 36;
constexpr std::size_t SnapshotFogEnd = 37;
constexpr std::size_t SnapshotMaxAnisotropy = 21;
constexpr std::uint32_t NoSnapshot = 0xffffffffu;

class StateBlock
{
public:
	std::optional<std::uint32_t> Value(std::size_t slot) const;
	void Set(std::size_t slot, std::optional<std::uint32_t> value);
	bool operator==(const StateBlock &other) const { return values == other.values && known == other.known; }
	bool operator!=(const StateBlock &other) const { return !(*this == other); }
	std::uint64_t Version() const { return version; }

private:
	static inline std::atomic<std::uint64_t> s_versions{0};
	std::uint64_t version = 0;
	std::array<std::uint32_t, SnapshotSlots> values{};
	std::bitset<SnapshotSlots> known;
};

constexpr std::size_t Render_State_Slot(std::size_t state)
{
	return state;
}

constexpr std::size_t Stage_State_Slot(std::size_t stage, std::size_t state)
{
	return SnapshotRenderStates + stage * SnapshotStageStates + state;
}

std::uint64_t Block_Hash(const StateBlock &block);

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
	void Discard_Live(StateBlock &live, bool deviceReset);
	void Changed(std::size_t slot, std::optional<std::uint32_t> oldValue, std::optional<std::uint32_t> newValue);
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
