#pragma once

#include "Capture.h"
#include "Reference.h"
#include "CaptureLayout.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace ShaderTrial
{

enum class AttributeFormat : uint8_t
{
	FromSource,
	Float1,
	Float2,
	Float3,
	Float4,
	Color
};

struct VertexAttribute
{
	unsigned location;
	unsigned source;
	AttributeFormat format = AttributeFormat::FromSource;
	uint32_t offset = 0;
};

struct VertexStream
{
	std::vector<uint8_t> bytes;
	uint32_t stride = 0;
};

struct GpuBuffer
{
	bool vertex;
	bool pixel;
	unsigned binding;
	unsigned metalVertexIndex;
	unsigned metalPixelIndex;
	std::vector<uint8_t> bytes;
};

struct GpuProgram
{
	std::string vertexEntry;
	std::string pixelEntry;
	std::string vertexMsl;
	std::string pixelMsl;
	std::vector<uint32_t> vertexSpirv;
	std::vector<uint32_t> pixelSpirv;
	std::vector<VertexAttribute> attributes;
	unsigned vertexConstantBinding = 1;
	unsigned pixelConstantBinding = 0;
	std::vector<std::pair<unsigned, unsigned>> textureBindings;
	unsigned vertexSpirvBinding = 0;
	unsigned pixelSpirvBinding = 1;
	unsigned samplerSpirvBase = 2;
	std::vector<GpuBuffer> buffers;
	std::vector<uint8_t> push;
	unsigned pushMetalVertexIndex = 0;
	unsigned pushMetalPixelIndex = 0;
	std::optional<std::array<float, 4>> crop;
	std::optional<VertexStream> stream;
};

std::optional<Frame> renderMetal(const Capture &capture, const GpuProgram &program, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height, std::string &error);
std::optional<Frame> renderVulkan(const Capture &capture, const GpuProgram &program, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height, std::string &error);

}
