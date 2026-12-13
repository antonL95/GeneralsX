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
	batch.ordered = draw.ordered;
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
			batch.pixelSize == pixelFloats &&
			((draw.uniformStamp != 0 && batch.uniformStamp == draw.uniformStamp) ||
				(std::ranges::equal(batch.vertexUniforms, draw.vertexUniforms) &&
					std::ranges::equal(batch.pixelUniforms, draw.pixelUniforms))) &&
			Same_Mesh_Run_State(batch.state, draw.state);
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
	if (Used == 0)
	{
		Clear();
		return true;
	}
	FlushOrder.resize(Used);
	for (std::size_t i = 0; i < Used; ++i)
		FlushOrder[i] = i;

	const auto batchLess = [&](std::size_t a, std::size_t b) {
		const Batch &left = Pending[a];
		const Batch &right = Pending[b];
		if (left.state.pipeline.value != right.state.pipeline.value)
			return left.state.pipeline.value < right.state.pipeline.value;
		if (left.state.stencilReference != right.state.stencilReference)
			return left.state.stencilReference < right.state.stencilReference;
		for (std::size_t i = 0; i < MaxPixelTextures; ++i)
		{
			if (left.state.textures[i].texture.value != right.state.textures[i].texture.value)
				return left.state.textures[i].texture.value < right.state.textures[i].texture.value;
			if (left.state.textures[i].sampler.value != right.state.textures[i].sampler.value)
				return left.state.textures[i].sampler.value < right.state.textures[i].sampler.value;
		}
		if (left.skinned != right.skinned)
			return left.skinned < right.skinned;
		if (left.mesh.vertices.value != right.mesh.vertices.value)
			return left.mesh.vertices.value < right.mesh.vertices.value;
		if (left.mesh.skin.value != right.mesh.skin.value)
			return left.mesh.skin.value < right.mesh.skin.value;
		if (left.mesh.indices.value != right.mesh.indices.value)
			return left.mesh.indices.value < right.mesh.indices.value;
		if (left.firstIndex != right.firstIndex)
			return left.firstIndex < right.firstIndex;
		return a < b;
	};

	for (std::size_t i = 0; i < Used;)
	{
		if (Pending[FlushOrder[i]].ordered)
		{
			++i;
			continue;
		}
		std::size_t end = i + 1;
		while (end < Used && !Pending[FlushOrder[end]].ordered)
			++end;
		if (end - i > 1)
			std::sort(FlushOrder.begin() + static_cast<std::ptrdiff_t>(i),
				FlushOrder.begin() + static_cast<std::ptrdiff_t>(end), batchLess);
		i = end;
	}

	const auto sameViewport = [](const Viewport &a, const Viewport &b) {
		return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height &&
			a.minDepth == b.minDepth && a.maxDepth == b.maxDepth;
	};
	const auto sameTextures = [](const std::array<TextureBinding, MaxPixelTextures> &a,
								 const std::array<TextureBinding, MaxPixelTextures> &b) {
		for (std::size_t i = 0; i < MaxPixelTextures; ++i)
		{
			if (a[i].texture.value != b[i].texture.value || a[i].sampler.value != b[i].sampler.value)
				return false;
		}
		return true;
	};

	bool success = true;
	bool stateBound = false;
	PipelineId boundPipeline{};
	Viewport boundViewport{};
	std::uint8_t boundStencil = 0;
	bool boundSkinned = false;
	BufferId boundVertices{};
	BufferId boundSkin{};
	BufferId boundIndices{};
	IndexFormat boundFormat = IndexFormat::UInt16;
	std::array<TextureBinding, MaxPixelTextures> boundTextures{};
	bool texturesBound = false;

	for (const std::size_t index : FlushOrder)
	{
		const Batch &batch = Pending[index];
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
		if (!stateBound)
			device.Set_Depth_Bias({});
		if (!stateBound || batch.state.pipeline.value != boundPipeline.value)
		{
			device.Set_Pipeline(batch.state.pipeline);
			boundPipeline = batch.state.pipeline;
		}
		if (!stateBound || !sameViewport(batch.state.viewport, boundViewport))
		{
			device.Set_Viewport(batch.state.viewport);
			device.Set_Scissor({static_cast<std::int32_t>(batch.state.viewport.x), static_cast<std::int32_t>(batch.state.viewport.y),
				static_cast<std::uint32_t>(batch.state.viewport.width), static_cast<std::uint32_t>(batch.state.viewport.height)});
			boundViewport = batch.state.viewport;
		}
		if (!stateBound || batch.state.stencilReference != boundStencil)
		{
			device.Set_Stencil_Reference(batch.state.stencilReference);
			boundStencil = batch.state.stencilReference;
		}
		const BufferId skinBuffer = batch.skinned ? batch.mesh.skin : BufferId{};
		if (!stateBound || batch.mesh.vertices.value != boundVertices.value || skinBuffer.value != boundSkin.value ||
			batch.skinned != boundSkinned)
		{
			const VertexBufferBinding streams[] = {{batch.mesh.vertices, 0}, {skinBuffer, 0}};
			device.Set_Vertex_Buffers(0, streams, batch.skinned ? 2 : 1);
			boundVertices = batch.mesh.vertices;
			boundSkin = skinBuffer;
		}
		if (!stateBound || batch.mesh.indices.value != boundIndices.value || batch.mesh.format != boundFormat)
		{
			device.Set_Index_Buffer(batch.mesh.indices, 0, batch.mesh.format);
			boundIndices = batch.mesh.indices;
			boundFormat = batch.mesh.format;
		}
		device.Set_Uniforms(ShaderStage::Vertex, {vs.buffer, vs.offset, static_cast<std::uint32_t>(batch.vertexUniforms.size())});
		device.Set_Uniforms(ShaderStage::Pixel, {ps.buffer, ps.offset, static_cast<std::uint32_t>(batch.pixelUniforms.size())});
		if (!stateBound || batch.skinned != boundSkinned)
		{
			device.Set_Storage(ShaderStage::Vertex, PaletteStorageSlot, batch.skinned ? palettes : StorageBinding{});
			boundSkinned = batch.skinned;
		}
		device.Set_Storage(ShaderStage::Vertex, InstanceStorageSlot,
			{vertex.buffer, vertex.offset, static_cast<std::uint32_t>(batch.vertexRecords.size() * sizeof(float))});
		device.Set_Storage(ShaderStage::Pixel, InstanceStorageSlot,
			{pixel.buffer, pixel.offset, static_cast<std::uint32_t>(batch.pixelRecords.size() * sizeof(float))});
		stateBound = true;
		if (!texturesBound || !sameTextures(batch.state.textures, boundTextures))
		{
			if (!device.Set_Textures(ShaderStage::Pixel, 0, batch.state.textures.data(), batch.state.textures.size()))
			{
				Stats.refused += batch.members;
				success = false;
				continue;
			}
			boundTextures = batch.state.textures;
			texturesBound = true;
		}
		if (!device.Try_Draw_Indexed({batch.indexCount, batch.firstIndex, 0, batch.members}))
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
