#include "RenderMemoryPools.h"

#include <algorithm>
#include <utility>

namespace Render
{
namespace
{
std::uint64_t Align_Up(std::uint64_t value, std::uint64_t alignment)
{
	return alignment <= 1 ? value : (value + alignment - 1) / alignment * alignment;
}
}

RangeAllocator::RangeAllocator(std::uint64_t size)
	: Capacity(size)
{
	if (size != 0)
		FreeRanges[0] = size;
}

bool RangeAllocator::Allocate(std::uint64_t size, std::uint64_t alignment, std::uint64_t &offset)
{
	if (size == 0)
		return false;
	for (auto range = FreeRanges.begin(); range != FreeRanges.end(); ++range)
	{
		const std::uint64_t start = range->first;
		const std::uint64_t length = range->second;
		const std::uint64_t aligned = Align_Up(start, alignment);
		if (aligned < start || aligned - start > length || length - (aligned - start) < size)
			continue;
		FreeRanges.erase(range);
		if (aligned > start)
			FreeRanges[start] = aligned - start;
		const std::uint64_t end = aligned + size;
		if (end < start + length)
			FreeRanges[end] = start + length - end;
		Taken[aligned] = size;
		UsedBytes += size;
		offset = aligned;
		return true;
	}
	return false;
}

bool RangeAllocator::Free(std::uint64_t offset)
{
	const auto taken = Taken.find(offset);
	if (taken == Taken.end())
		return false;
	std::uint64_t start = offset;
	std::uint64_t length = taken->second;
	UsedBytes -= length;
	Taken.erase(taken);
	auto next = FreeRanges.lower_bound(start);
	if (next != FreeRanges.begin())
	{
		const auto previous = std::prev(next);
		if (previous->first + previous->second == start)
		{
			start = previous->first;
			length += previous->second;
			FreeRanges.erase(previous);
		}
	}
	if (next != FreeRanges.end() && start + length == next->first)
	{
		length += next->second;
		FreeRanges.erase(next);
	}
	FreeRanges[start] = length;
	return true;
}

MemoryPools::MemoryPools(MemoryBlockSource source)
	: Source(std::move(source))
{
}

MemoryPools::~MemoryPools()
{
	for (const Block &block : Blocks)
		Source.destroy(block.handle);
	for (const auto &dedicated : Dedicated)
		Source.destroy(dedicated.first);
}

std::size_t MemoryPools::Block_Count() const
{
	return Blocks.size() + Dedicated.size();
}

PoolAllocation MemoryPools::Allocate(std::uint32_t memoryType, ResourceTiling tiling, std::uint64_t size,
	std::uint64_t alignment)
{
	PoolAllocation allocation;
	if (size == 0)
		return allocation;
	allocation.memoryType = memoryType;
	allocation.tiling = tiling;
	allocation.size = size;
	if (size > DedicatedAbove)
	{
		std::uint64_t handle = 0;
		if (!Source.create(memoryType, size, handle) || handle == 0)
			return {};
		Dedicated[handle] = size;
		allocation.block = handle;
		allocation.dedicated = true;
		UsedBytes += size;
		ReservedBytes += size;
		return allocation;
	}
	for (Block &block : Blocks)
	{
		if (block.memoryType != memoryType || block.tiling != tiling)
			continue;
		if (block.ranges->Allocate(size, alignment, allocation.offset))
		{
			allocation.block = block.handle;
			UsedBytes += size;
			return allocation;
		}
	}
	std::uint64_t handle = 0;
	if (!Source.create(memoryType, BlockBytes, handle) || handle == 0)
		return {};
	Blocks.push_back({handle, memoryType, tiling, std::make_unique<RangeAllocator>(BlockBytes)});
	ReservedBytes += BlockBytes;
	if (!Blocks.back().ranges->Allocate(size, alignment, allocation.offset))
		return {};
	allocation.block = handle;
	UsedBytes += size;
	return allocation;
}

void MemoryPools::Free(const PoolAllocation &allocation)
{
	if (!allocation)
		return;
	if (allocation.dedicated)
	{
		const auto found = Dedicated.find(allocation.block);
		if (found == Dedicated.end())
			return;
		UsedBytes -= found->second;
		ReservedBytes -= found->second;
		Source.destroy(found->first);
		Dedicated.erase(found);
		return;
	}
	Block *block = Find_Block(allocation.block);
	if (block == nullptr || !block->ranges->Free(allocation.offset))
		return;
	UsedBytes -= allocation.size;
	Release_Spare_Blocks(allocation.memoryType, allocation.tiling);
}

MemoryPools::Block *MemoryPools::Find_Block(std::uint64_t handle)
{
	const auto found = std::find_if(Blocks.begin(), Blocks.end(), [handle](const Block &block) { return block.handle == handle; });
	return found == Blocks.end() ? nullptr : &*found;
}

void MemoryPools::Release_Spare_Blocks(std::uint32_t memoryType, ResourceTiling tiling)
{
	bool keptOne = false;
	for (auto block = Blocks.begin(); block != Blocks.end();)
	{
		if (block->memoryType != memoryType || block->tiling != tiling || !block->ranges->Empty())
		{
			++block;
			continue;
		}
		if (!keptOne)
		{
			keptOne = true;
			++block;
			continue;
		}
		Source.destroy(block->handle);
		ReservedBytes -= BlockBytes;
		block = Blocks.erase(block);
	}
}
}
