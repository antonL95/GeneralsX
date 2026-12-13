#pragma once

#include "RenderMeshRuns.h"
#include "RenderStaticMeshes.h"

#include <optional>
#include <unordered_map>

namespace Render
{

struct InstanceDraw
{
	MeshRunState state;
	const StaticMesh *mesh = nullptr;
	std::uint32_t firstIndex = 0;
	std::uint32_t indexCount = 0;
	std::span<const std::uint8_t> vertexUniforms, pixelUniforms;
	std::span<const float> vertexInstance, pixelInstance;
	std::optional<std::uint32_t> palette;
	std::uint64_t uniformStamp = 0;
	bool ordered = false;
};

struct InstanceBatchCounters
{
	std::uint32_t instances = 0;
	std::uint32_t draws = 0;
	std::uint32_t refused = 0;
};

bool Add_Skin_Stream(VertexLayoutDesc &layout);

struct InstanceRecords
{
	std::span<float> vertex, pixel;
};

class InstanceBatches
{
public:
	bool Append(const InstanceDraw &draw);
	std::optional<InstanceRecords> Open_Record(const InstanceDraw &draw, std::size_t vertexFloats, std::size_t pixelFloats);
	bool Flush(Device &device, const StorageBinding &palettes);
	void Clear();
	const InstanceBatchCounters &Counters() const { return Stats; }
	void Reset_Counters() { Stats = {}; }

private:
	struct Batch
	{
		MeshRunState state;
		StaticMesh mesh;
		std::uint32_t firstIndex, indexCount;
		std::vector<std::uint8_t> vertexUniforms, pixelUniforms;
		std::vector<float> vertexRecords, pixelRecords;
		std::size_t vertexSize, pixelSize;
		std::uint64_t uniformStamp = 0;
		bool skinned;
		bool ordered = false;
		std::uint32_t members = 0;
	};

	struct OpenBatches
	{
		std::uint64_t generation = 0;
		std::vector<std::size_t> indices;
	};

	Batch &Add_Batch(const InstanceDraw &draw, std::size_t vertexFloats, std::size_t pixelFloats);

	std::vector<Batch> Pending;
	std::vector<std::size_t> FlushOrder;
	std::size_t Used = 0;
	std::unordered_map<const StaticMesh *, OpenBatches> Open;
	std::uint64_t Generation = 1;
	InstanceBatchCounters Stats;
};

}
