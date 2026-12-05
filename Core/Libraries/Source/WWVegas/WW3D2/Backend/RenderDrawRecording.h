#pragma once

#include "RenderDevice.h"

#include <algorithm>
#include <array>
#include <string>
#include <vector>

namespace Render
{

struct RecordedPipeline
{
	PipelineDesc desc;
	std::string label;
};

struct DrawRecording
{
	std::array<VertexBufferBinding, MaxVertexStreams> vertices{};
	Viewport viewport;
	ScissorRect scissor;
	DepthBias depthBias;
	std::uint8_t stencilReference = 0;
	std::uint32_t sequence = 0;
	std::string passLabel;
	std::vector<std::string> labels;

	void Begin_Pass(const char *label, std::uint32_t width, std::uint32_t height)
	{
		vertices = {};
		viewport = {0, 0, float(width), float(height), 0, 1};
		scissor = {0, 0, width, height};
		depthBias = {};
		stencilReference = 0;
		passLabel = label ? label : "";
	}

	template<typename BufferBytes>
	void Emit(DrawRecorder &recorder, DrawRecord record, const RecordedPipeline &pipeline,
		const VertexLayoutDesc *layout, const TextureBinding *vertexTextures, const TextureBinding *pixelTextures,
		const std::array<UniformBinding, 2> &uniforms, BufferBytes bufferBytes)
	{
		const auto boundVertices = vertices;
		std::array<const void *, MaxVertexStreams> vertexBytes{};
		for (std::size_t stream = 0; stream < boundVertices.size(); ++stream)
		{
			const auto &binding = boundVertices[stream];
			if (binding.buffer)
				vertexBytes[stream] = bufferBytes(binding.buffer, binding.offset, 1);
		}
		std::array<TextureBinding, MaxVertexTextures> boundVertexTextures{};
		std::array<TextureBinding, MaxPixelTextures> boundPixelTextures{};
		std::copy_n(vertexTextures, boundVertexTextures.size(), boundVertexTextures.begin());
		std::copy_n(pixelTextures, boundPixelTextures.size(), boundPixelTextures.begin());
		PipelineDesc desc = pipeline.desc;
		desc.label = pipeline.label.empty() ? nullptr : pipeline.label.c_str();
		const std::string label = labels.empty() ? passLabel : labels.back();
		record.sequence = sequence++;
		record.pipelineDesc = &desc;
		record.vertexLayout = layout;
		record.vertexBuffers = boundVertices.data();
		record.vertexBytes = vertexBytes.data();
		if (record.indexBuffer)
			record.indexBytes = bufferBytes(record.indexBuffer, record.indexOffset,
				record.indexFormat == IndexFormat::UInt32 ? 4 : 2);
		record.vertexTextures = boundVertexTextures.data();
		record.pixelTextures = boundPixelTextures.data();
		record.vertexUniforms = bufferBytes(uniforms[0].buffer, uniforms[0].offset, uniforms[0].bytes);
		record.vertexUniformBytes = record.vertexUniforms ? uniforms[0].bytes : 0;
		record.pixelUniforms = bufferBytes(uniforms[1].buffer, uniforms[1].offset, uniforms[1].bytes);
		record.pixelUniformBytes = record.pixelUniforms ? uniforms[1].bytes : 0;
		record.viewport = viewport;
		record.scissor = scissor;
		record.depthBias = depthBias;
		record.stencilReference = stencilReference;
		record.label = label.empty() ? nullptr : label.c_str();
		recorder.Record(record);
	}
};

}
