#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace Render
{
class RangeAllocator
{
public:
	explicit RangeAllocator(std::uint64_t size);

	bool Allocate(std::uint64_t size, std::uint64_t alignment, std::uint64_t &offset);
	bool Free(std::uint64_t offset);
	std::uint64_t Size() const { return Capacity; }
	std::uint64_t Used() const { return UsedBytes; }
	bool Empty() const { return Taken.empty(); }
	std::size_t Free_Range_Count() const { return FreeRanges.size(); }

private:
	std::uint64_t Capacity = 0;
	std::uint64_t UsedBytes = 0;
	std::map<std::uint64_t, std::uint64_t> FreeRanges;
	std::map<std::uint64_t, std::uint64_t> Taken;
};

enum class ResourceTiling : std::uint8_t
{
	Linear,
	Optimal
};

struct MemoryBlockSource
{
	std::function<bool(std::uint32_t memoryType, std::uint64_t bytes, std::uint64_t &handle)> create;
	std::function<void(std::uint64_t handle)> destroy;
};

struct PoolAllocation
{
	std::uint64_t block = 0;
	std::uint64_t offset = 0;
	std::uint64_t size = 0;
	std::uint32_t memoryType = 0;
	ResourceTiling tiling = ResourceTiling::Linear;
	bool dedicated = false;
	explicit operator bool() const { return block != 0; }
};

class MemoryPools
{
public:
	static constexpr std::uint64_t BlockBytes = 64ull << 20;
	static constexpr std::uint64_t DedicatedAbove = 32ull << 20;

	explicit MemoryPools(MemoryBlockSource source);
	~MemoryPools();
	MemoryPools(const MemoryPools &) = delete;
	MemoryPools &operator=(const MemoryPools &) = delete;

	PoolAllocation Allocate(std::uint32_t memoryType, ResourceTiling tiling, std::uint64_t size, std::uint64_t alignment);
	void Free(const PoolAllocation &allocation);
	std::uint64_t Used_Bytes() const { return UsedBytes; }
	std::uint64_t Block_Bytes() const { return ReservedBytes; }
	std::size_t Block_Count() const;

private:
	struct Block
	{
		std::uint64_t handle = 0;
		std::uint32_t memoryType = 0;
		ResourceTiling tiling = ResourceTiling::Linear;
		std::unique_ptr<RangeAllocator> ranges;
	};

	Block *Find_Block(std::uint64_t handle);
	void Release_Spare_Blocks(std::uint32_t memoryType, ResourceTiling tiling);

	MemoryBlockSource Source;
	std::vector<Block> Blocks;
	std::map<std::uint64_t, std::uint64_t> Dedicated;
	std::uint64_t UsedBytes = 0;
	std::uint64_t ReservedBytes = 0;
};
}
