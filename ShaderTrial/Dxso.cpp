#include "Dxso.h"

#include "DxsoBridge.h"
#include "RetailShader/Msl.h"
#include "SpirvPatch.h"

#include <cstring>
#include <fstream>

namespace ShaderTrial
{
namespace
{

constexpr uint32_t intConstants = 16;
constexpr uint32_t specStateBinding = 31;
constexpr uint32_t specStateBytes = 60;
constexpr uint32_t clipPlaneBinding = 3;
constexpr uint32_t clipPlaneBytes = 96;
constexpr uint32_t sharedPixelBinding = 12;
constexpr uint32_t sharedPixelBytes = 376;
constexpr uint32_t pushBytes = 52;
constexpr uint32_t pushAlphaRefOffset = 24;
constexpr uint32_t compareGreaterOrEqual = 6;
constexpr uint32_t compareAlways = 7;
constexpr uint32_t alphaCompareShift = 21;

void saveSpirv(const std::string &path, const std::vector<uint32_t> &code)
{
	std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char *>(code.data()),
		static_cast<std::streamsize>(code.size() * sizeof(uint32_t)));
}

std::vector<uint8_t> constantBuffer(const Shader &shader, const std::array<std::array<float, 4>, 256> &floats,
	uint32_t floatCount)
{
	std::vector<uint8_t> bytes(dxsoFloatOffset(shader.pixel) + floatCount * 16u, 0);
	auto *ints = reinterpret_cast<int32_t *>(bytes.data());
	auto *values = reinterpret_cast<float *>(bytes.data() + dxsoFloatOffset(shader.pixel));
	for (uint32_t i = 0; i < floatCount; ++i)
		std::memcpy(values + i * 4, floats[i].data(), 16);
	for (const auto &instruction : shader.code)
	{
		const uint32_t index = instruction.destination.index;
		if (instruction.opcode == OpDef && index < floatCount)
			std::memcpy(values + index * 4, instruction.literal.data(), 16);
		if (instruction.opcode == OpDefi && index < intConstants)
			std::memcpy(ints + index * 4, instruction.literal.data(), 16);
	}
	return bytes;
}

std::vector<VertexAttribute> inputAttributes(const Shader &vs)
{
	std::vector<VertexAttribute> attributes;
	for (const auto &instruction : vs.code)
		if (instruction.opcode == OpDcl && instruction.destination.type == RegInput)
			attributes.push_back({instruction.destination.index, attributeLocation(instruction.usage, instruction.usageIndex)});
	return attributes;
}

}

std::optional<GpuProgram> dxsoProgram(const Capture &capture, const Shader &vs, const Shader &ps,
	const ConstantBlock &vsConstants, bool metal, const std::string &folder, std::string &error)
{
	auto vertex = compileDxso(capture.vs, false, error);
	if (!vertex)
		return std::nullopt;
	auto pixel = compileDxso(capture.ps, true, error);
	if (!pixel)
		return std::nullopt;
	for (uint32_t location = 0; location < 32; ++location)
		if ((pixel->inputMask >> location & 1u) && !(vertex->outputMask >> location & 1u))
			if (!zeroUnwrittenInput(pixel->spirv, location, error))
				return std::nullopt;
	saveSpirv(folder + "/dxso-vs.spv", vertex->spirv);
	saveSpirv(folder + "/dxso-ps.spv", pixel->spirv);

	GpuProgram program;
	program.attributes = inputAttributes(vs);
	program.crop = std::array<float, 4>{vsConstants.viewport[0], vsConstants.viewport[1], vsConstants.viewport[2],
		vsConstants.viewport[3]};

	uint32_t specWords[specStateBytes / 4] = {};
	specWords[1] = (capture.alphaTest ? compareGreaterOrEqual : compareAlways) << alphaCompareShift;
	for (unsigned i = 0; i < 16; ++i)
		if (capture.vsBooleans[i])
			specWords[3] |= 1u << i;
	const auto *specBytes = reinterpret_cast<const uint8_t *>(specWords);
	const std::vector<uint8_t> specState(specBytes, specBytes + specStateBytes);

	program.buffers.push_back({true, false, dxsoConstantSlot(false), 1, 0, constantBuffer(vs, capture.vsFloats, 256)});
	program.buffers.push_back({true, false, clipPlaneBinding, 2, 0, std::vector<uint8_t>(clipPlaneBytes, 0)});
	program.buffers.push_back({false, true, dxsoConstantSlot(true), 0, 0, constantBuffer(ps, capture.psFloats, 224)});
	program.buffers.push_back({false, true, sharedPixelBinding, 0, 1, std::vector<uint8_t>(sharedPixelBytes, 0)});
	program.buffers.push_back({true, true, specStateBinding, 3, 2, specState});
	program.push.assign(pushBytes, 0);
	std::memcpy(program.push.data() + pushAlphaRefOffset, &capture.alphaRef, 4);
	program.pushMetalVertexIndex = 4;
	program.pushMetalPixelIndex = 3;

	if (!metal)
	{
		program.vertexEntry = program.pixelEntry = "main";
		program.vertexSpirv = std::move(vertex->spirv);
		program.pixelSpirv = std::move(pixel->spirv);
		for (const auto &sampler : capture.samplers)
			program.textureBindings.emplace_back(sampler.slot, dxsoImageSlot(true, sampler.slot));
		return program;
	}

	RetailShader::MslOptions vertexOptions, pixelOptions;
	pixelOptions.pixel = true;
	for (const auto &buffer : program.buffers)
	{
		if (buffer.vertex)
			vertexOptions.resources.push_back({0, buffer.binding, buffer.metalVertexIndex, false});
		if (buffer.pixel)
			pixelOptions.resources.push_back({0, buffer.binding, buffer.metalPixelIndex, false});
	}
	vertexOptions.resources.push_back({0, 0, program.pushMetalVertexIndex, true});
	pixelOptions.resources.push_back({0, 0, program.pushMetalPixelIndex, true});
	for (uint32_t slot = 0; slot < 16; ++slot)
		pixelOptions.resources.push_back({0, dxsoImageSlot(true, slot), slot, false});
	const auto vertexMsl = RetailShader::mslFromSpirv(vertex->spirv, vertexOptions, error);
	if (!vertexMsl)
		return std::nullopt;
	const auto pixelMsl = RetailShader::mslFromSpirv(pixel->spirv, pixelOptions, error);
	if (!pixelMsl)
		return std::nullopt;
	std::ofstream(folder + "/dxso-vs.metal") << vertexMsl->text;
	std::ofstream(folder + "/dxso-ps.metal") << pixelMsl->text;
	program.vertexEntry = vertexMsl->entry;
	program.pixelEntry = pixelMsl->entry;
	program.vertexMsl = vertexMsl->text;
	program.pixelMsl = pixelMsl->text;
	return program;
}

}
