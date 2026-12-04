#include "RenderHeldArrays.h"

#include <cstring>

namespace Render
{

namespace
{
BufferId Create_With(Device &device, BufferUsage usage, const void *data, std::uint32_t bytes)
{
	BufferDesc desc;
	desc.usage = usage;
	desc.bytes = bytes;
	desc.initialData = data;
	return device.Create_Buffer(desc);
}

TransientAllocation Copy_To_Transient(Device &device, BufferUsage usage, const void *data, std::uint32_t bytes)
{
	TransientAllocation allocation = device.Allocate_Transient(usage, bytes);
	if (allocation)
		std::memcpy(allocation.cpu, data, bytes);
	return allocation;
}
}

HeldArrays::HeldArrays(Device &device) : Layer(device) {}

HeldArrays::~HeldArrays()
{
	for (auto &entry : Entries)
		Free(entry.second);
}

void HeldArrays::Next_Frame()
{
	++Frame;
}

HeldWrite HeldArrays::Write(std::uint64_t key, std::uint64_t generation, const void *vertices, std::uint32_t vertexBytes,
	const void *indices, std::uint32_t indexBytes)
{
	HeldWrite outcome;
	++Totals.writes;
	if ((vertexBytes == 0 && indexBytes == 0) || (vertexBytes != 0 && vertices == nullptr) || (indexBytes != 0 && indices == nullptr))
	{
		++Totals.failed;
		return outcome;
	}
	const auto found = Entries.find(key);
	if (found == Entries.end())
	{
		Entry entry;
		if (!Fill(entry, vertices, vertexBytes, indices, indexBytes))
		{
			++Totals.failed;
			return outcome;
		}
		entry.generation = generation;
		entry.usedFrame = Frame;
		++Totals.created;
		++Totals.arrays;
		outcome.result = HeldWriteResult::Created;
		outcome.vertices = entry.vertices;
		outcome.indices = entry.indices;
		Entries.emplace(key, entry);
		return outcome;
	}
	Entry &entry = found->second;
	entry.usedFrame = Frame;
	outcome.vertices = entry.vertices;
	outcome.indices = entry.indices;
	if (entry.generation == generation)
	{
		++Totals.same;
		outcome.result = HeldWriteResult::Same;
		return outcome;
	}
	if (entry.drawnFrame == Frame)
	{
		if (vertexBytes != 0)
			outcome.transientVertices = Copy_To_Transient(Layer, BufferUsage::Vertex, vertices, vertexBytes);
		if (indexBytes != 0)
			outcome.transientIndices = Copy_To_Transient(Layer, BufferUsage::Index, indices, indexBytes);
		if ((vertexBytes != 0 && !outcome.transientVertices) || (indexBytes != 0 && !outcome.transientIndices))
		{
			++Totals.failed;
			outcome.result = HeldWriteResult::Failed;
			return outcome;
		}
		++Totals.fallback;
		Totals.fallbackBytes += static_cast<std::uint64_t>(vertexBytes) + indexBytes;
		outcome.result = HeldWriteResult::Fallback;
		return outcome;
	}
	if (entry.vertexBytes == vertexBytes && entry.indexBytes == indexBytes)
	{
		if (vertexBytes != 0)
			Layer.Update_Buffer(entry.vertices, 0, vertices, vertexBytes);
		if (indexBytes != 0)
			Layer.Update_Buffer(entry.indices, 0, indices, indexBytes);
		Totals.uploadedBytes += static_cast<std::uint64_t>(vertexBytes) + indexBytes;
	}
	else
	{
		Free(entry);
		--Totals.arrays;
		if (!Fill(entry, vertices, vertexBytes, indices, indexBytes))
		{
			Entries.erase(found);
			++Totals.failed;
			outcome = HeldWrite{};
			return outcome;
		}
		++Totals.arrays;
	}
	entry.generation = generation;
	++Totals.replaced;
	outcome.result = HeldWriteResult::Replaced;
	outcome.vertices = entry.vertices;
	outcome.indices = entry.indices;
	return outcome;
}

void HeldArrays::Mark_Drawn(std::uint64_t key)
{
	const auto found = Entries.find(key);
	if (found != Entries.end())
		found->second.drawnFrame = found->second.usedFrame = Frame;
}

HeldTrim HeldArrays::Trim(std::uint64_t unusedFrames)
{
	HeldTrim trim;
	for (auto it = Entries.begin(); it != Entries.end();)
	{
		if (Frame - it->second.usedFrame <= unusedFrames)
		{
			++it;
			continue;
		}
		const std::uint64_t bytes = static_cast<std::uint64_t>(it->second.vertexBytes) + it->second.indexBytes;
		Free(it->second);
		--Totals.arrays;
		++trim.arrays;
		trim.bytes += bytes;
		it = Entries.erase(it);
	}
	Totals.trimmed += trim.arrays;
	Totals.trimmedBytes += trim.bytes;
	return trim;
}

void HeldArrays::Release(std::uint64_t key)
{
	const auto found = Entries.find(key);
	if (found == Entries.end())
		return;
	Free(found->second);
	--Totals.arrays;
	Entries.erase(found);
}

BufferId HeldArrays::Vertex_Buffer(std::uint64_t key) const
{
	const auto found = Entries.find(key);
	return found == Entries.end() ? BufferId{} : found->second.vertices;
}

BufferId HeldArrays::Index_Buffer(std::uint64_t key) const
{
	const auto found = Entries.find(key);
	return found == Entries.end() ? BufferId{} : found->second.indices;
}

std::uint64_t HeldArrays::Generation(std::uint64_t key) const
{
	const auto found = Entries.find(key);
	return found == Entries.end() ? 0 : found->second.generation;
}

bool HeldArrays::Fill(Entry &entry, const void *vertices, std::uint32_t vertexBytes, const void *indices, std::uint32_t indexBytes)
{
	if (vertexBytes != 0)
	{
		entry.vertices = Create_With(Layer, BufferUsage::Vertex, vertices, vertexBytes);
		if (!entry.vertices)
			return false;
	}
	if (indexBytes != 0)
	{
		entry.indices = Create_With(Layer, BufferUsage::Index, indices, indexBytes);
		if (!entry.indices)
		{
			if (entry.vertices)
				Layer.Release_Buffer(entry.vertices);
			entry.vertices = {};
			return false;
		}
	}
	entry.vertexBytes = vertexBytes;
	entry.indexBytes = indexBytes;
	Totals.heldBytes += static_cast<std::uint64_t>(vertexBytes) + indexBytes;
	return true;
}

void HeldArrays::Free(Entry &entry)
{
	if (entry.vertices)
		Layer.Release_Buffer(entry.vertices);
	if (entry.indices)
		Layer.Release_Buffer(entry.indices);
	Totals.heldBytes -= static_cast<std::uint64_t>(entry.vertexBytes) + entry.indexBytes;
	entry.vertices = {};
	entry.indices = {};
	entry.vertexBytes = 0;
	entry.indexBytes = 0;
}

}
