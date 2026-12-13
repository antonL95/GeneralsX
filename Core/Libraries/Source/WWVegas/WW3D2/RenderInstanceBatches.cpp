#include "RenderInstanceBatches.h"

#include "RenderSkinGeometry.h"
#include "RetailShader/Translator.h"

#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstring>

namespace Render
{
namespace
{

TransientAllocation Upload(Device &device, BufferUsage usage, std::span<const std::byte> bytes)
{
	if (bytes.empty() || bytes.size() > UINT32_MAX)
		return {};
	const auto allocation = device.Allocate_Transient(usage, static_cast<std::uint32_t>(bytes.size()));
	if (allocation)
		std::memcpy(allocation.cpu, bytes.data(), bytes.size());
	return allocation;
}

}

bool Add_Skin_Stream(VertexLayoutDesc &layout)
{
	static_assert(RetailShader::skinLocationCount == 6);
	if (layout.streamCount != 1 || layout.attributeCount + RetailShader::skinLocationCount > MaxVertexAttributes)
		return false;
	for (unsigned i = 0; i < layout.attributeCount; ++i)
		if (layout.attributes[i].location >= RetailShader::skinFirstLocation)
			return false;
	constexpr std::array offsets{
		offsetof(SkinVertex, position1), offsetof(SkinVertex, normal1), offsetof(SkinVertex, tangent1),
		offsetof(SkinVertex, binormal1), offsetof(SkinVertex, bones), offsetof(SkinVertex, weights),
	};
	for (unsigned i = 0; i < offsets.size(); ++i)
		layout.attributes[layout.attributeCount++] = {RetailShader::skinFirstLocation + i, 1,
			static_cast<std::uint32_t>(offsets[i]), i < 4 ? AttributeFormat::Float3 : AttributeFormat::Float2};
	layout.streams[1].stride = sizeof(SkinVertex);
	layout.streamCount = 2;
	return true;
}

InstanceBatches::Batch &InstanceBatches::Add_Batch(const InstanceDraw &draw, std::size_t vertexFloats, std::size_t pixelFloats)
{
	if (Used == Pending.size())
		Pending.emplace_back();
	Batch &batch = Pending[Used++];
	batch.state = draw.state;
	batch.mesh = *draw.mesh;
	batch.firstIndex = draw.firstIndex;
	batch.indexCount = draw.indexCount;
	batch.vertexUniforms.assign(draw.vertexUniforms.begin(), draw.vertexUniforms.end());
	batch.pixelUniforms.assign(draw.pixelUniforms.begin(), draw.pixelUniforms.end());
	batch.vertexRecords.clear();
	batch.pixelRecords.clear();
	batch.vertexSize = vertexFloats;
	batch.pixelSize = pixelFloats;
	batch.uniformStamp = draw.uniformStamp;
	batch.skinned = draw.palette.has_value();
	batch.members = 0;
	return batch;
}

bool InstanceBatches::Append(const InstanceDraw &draw)
{
	const auto records = Open_Record(draw, draw.vertexInstance.size(), draw.pixelInstance.size());
	if (!records)
		return false;
	std::ranges::copy(draw.vertexInstance, records->vertex.begin());
	std::ranges::copy(draw.pixelInstance, records->pixel.begin());
	return true;
}

std::optional<InstanceRecords> InstanceBatches::Open_Record(const InstanceDraw &draw, std::size_t vertexFloats,
	std::size_t pixelFloats)
{
	if (!draw.mesh || !draw.mesh->vertices || !draw.mesh->indices || !draw.state.pipeline ||
		!draw.indexCount || draw.firstIndex > draw.mesh->indexCount ||
		draw.indexCount > draw.mesh->indexCount - draw.firstIndex ||
		(draw.palette && !draw.mesh->skin) || vertexFloats % 4 || pixelFloats % 4)
	{
		++Stats.refused;
		return std::nullopt;
	}

	if (draw.ordered)
		++Generation;
	auto &open = Open[draw.mesh];
	if (open.generation != Generation)
	{
		open.generation = Generation;
		open.indices.clear();
	}
	const auto match = std::find_if(open.indices.begin(), open.indices.end(), [&](std::size_t index) {
		const Batch &batch = Pending[index];
		return batch.firstIndex == draw.firstIndex && batch.indexCount == draw.indexCount &&
			batch.skinned == draw.palette.has_value() && batch.vertexSize == vertexFloats &&
			batch.pixelSize == pixelFloats && Same_Mesh_Run_State(batch.state, draw.state) &&
			((draw.uniformStamp != 0 && batch.uniformStamp == draw.uniformStamp) ||
				(std::ranges::equal(batch.vertexUniforms, draw.vertexUniforms) &&
					std::ranges::equal(batch.pixelUniforms, draw.pixelUniforms)));
	});
	Batch *batch;
	if (match == open.indices.end())
	{
		open.indices.push_back(Used);
		batch = &Add_Batch(draw, vertexFloats, pixelFloats);
	}
	else
	{
		batch = &Pending[*match];
	}
	if (draw.palette)
		batch->vertexRecords.insert(batch->vertexRecords.end(), {std::bit_cast<float>(*draw.palette), 0.0f, 0.0f, 0.0f});
	const std::size_t vertexStart = batch->vertexRecords.size();
	const std::size_t pixelStart = batch->pixelRecords.size();
	batch->vertexRecords.resize(vertexStart + vertexFloats);
	batch->pixelRecords.resize(pixelStart + pixelFloats);
	++batch->members;
	if (draw.ordered)
		++Generation;
	++Stats.instances;
	return InstanceRecords{std::span(batch->vertexRecords).subspan(vertexStart, vertexFloats),
		std::span(batch->pixelRecords).subspan(pixelStart, pixelFloats)};
}

bool InstanceBatches::Flush(Device &device, const StorageBinding &palettes)
{
	bool success = true;
	for (const Batch &batch : std::span(Pending).first(Used))
	{
		const auto vs = Upload(device, BufferUsage::Uniform, std::as_bytes(std::span(batch.vertexUniforms)));
		const auto ps = Upload(device, BufferUsage::Uniform, std::as_bytes(std::span(batch.pixelUniforms)));
		const auto vertex = Upload(device, BufferUsage::Storage, std::as_bytes(std::span(batch.vertexRecords)));
		const auto pixel = Upload(device, BufferUsage::Storage, std::as_bytes(std::span(batch.pixelRecords)));
		if ((!vs && !batch.vertexUniforms.empty()) || (!ps && !batch.pixelUniforms.empty()) ||
			(!vertex && !batch.vertexRecords.empty()) || (!pixel && !batch.pixelRecords.empty()) ||
			(batch.skinned && !palettes.buffer))
		{
			Stats.refused += batch.members;
			success = false;
			continue;
		}
		device.Set_Pipeline(batch.state.pipeline);
		device.Set_Viewport(batch.state.viewport);
		device.Set_Scissor({static_cast<std::int32_t>(batch.state.viewport.x), static_cast<std::int32_t>(batch.state.viewport.y),
			static_cast<std::uint32_t>(batch.state.viewport.width), static_cast<std::uint32_t>(batch.state.viewport.height)});
		device.Set_Depth_Bias({});
		device.Set_Stencil_Reference(batch.state.stencilReference);
		const VertexBufferBinding streams[] = {{batch.mesh.vertices, 0}, {batch.skinned ? batch.mesh.skin : BufferId{}, 0}};
		device.Set_Vertex_Buffers(0, streams, batch.skinned ? 2 : 1);
		device.Set_Index_Buffer(batch.mesh.indices, 0, batch.mesh.format);
		device.Set_Uniforms(ShaderStage::Vertex, {vs.buffer, vs.offset, static_cast<std::uint32_t>(batch.vertexUniforms.size())});
		device.Set_Uniforms(ShaderStage::Pixel, {ps.buffer, ps.offset, static_cast<std::uint32_t>(batch.pixelUniforms.size())});
		device.Set_Storage(ShaderStage::Vertex, PaletteStorageSlot, batch.skinned ? palettes : StorageBinding{});
		device.Set_Storage(ShaderStage::Vertex, InstanceStorageSlot,
			{vertex.buffer, vertex.offset, static_cast<std::uint32_t>(batch.vertexRecords.size() * sizeof(float))});
		device.Set_Storage(ShaderStage::Pixel, InstanceStorageSlot,
			{pixel.buffer, pixel.offset, static_cast<std::uint32_t>(batch.pixelRecords.size() * sizeof(float))});
		if (!device.Set_Textures(ShaderStage::Pixel, 0, batch.state.textures.data(), batch.state.textures.size()) ||
			!device.Try_Draw_Indexed({batch.indexCount, batch.firstIndex, 0, batch.members}))
		{
			Stats.refused += batch.members;
			success = false;
			continue;
		}
		++Stats.draws;
	}
	Clear();
	return success;
}

void InstanceBatches::Clear()
{
	Used = 0;
	++Generation;
}

}
