#pragma once

#include "RenderDevice.h"

#include <cstdint>
#include <map>

namespace Render
{

enum class HeldWriteResult : std::uint8_t
{
	Created,
	Same,
	Replaced,
	Fallback,
	Failed
};

struct HeldWrite
{
	HeldWriteResult result = HeldWriteResult::Failed;
	BufferId vertices;
	BufferId indices;
	TransientAllocation transientVertices;
	TransientAllocation transientIndices;
};

struct HeldArrayStats
{
	std::uint64_t writes = 0;
	std::uint64_t created = 0;
	std::uint64_t same = 0;
	std::uint64_t replaced = 0;
	std::uint64_t fallback = 0;
	std::uint64_t failed = 0;
	std::uint64_t uploadedBytes = 0;
	std::uint64_t fallbackBytes = 0;
	std::uint64_t arrays = 0;
	std::uint64_t heldBytes = 0;
	std::uint64_t trimmed = 0;
	std::uint64_t trimmedBytes = 0;
};

struct HeldTrim
{
	std::uint64_t arrays = 0;
	std::uint64_t bytes = 0;
};

class HeldArrays
{
public:
	explicit HeldArrays(Device &device);
	~HeldArrays();
	HeldArrays(const HeldArrays &) = delete;
	HeldArrays &operator=(const HeldArrays &) = delete;

	void Next_Frame();
	HeldWrite Write(std::uint64_t key, std::uint64_t generation, const void *vertices, std::uint32_t vertexBytes,
		const void *indices, std::uint32_t indexBytes);
	void Mark_Drawn(std::uint64_t key);
	void Release(std::uint64_t key);
	HeldTrim Trim(std::uint64_t unusedFrames);

	BufferId Vertex_Buffer(std::uint64_t key) const;
	BufferId Index_Buffer(std::uint64_t key) const;
	std::uint64_t Generation(std::uint64_t key) const;
	const HeldArrayStats &Stats() const { return Totals; }

private:
	struct Entry
	{
		BufferId vertices;
		BufferId indices;
		std::uint32_t vertexBytes = 0;
		std::uint32_t indexBytes = 0;
		std::uint64_t generation = 0;
		std::uint64_t drawnFrame = 0;
		std::uint64_t usedFrame = 0;
	};

	Device &Layer;
	std::uint64_t Frame = 1;
	std::map<std::uint64_t, Entry> Entries;
	HeldArrayStats Totals;

	bool Fill(Entry &entry, const void *vertices, std::uint32_t vertexBytes, const void *indices, std::uint32_t indexBytes);
	void Free(Entry &entry);
};

}
