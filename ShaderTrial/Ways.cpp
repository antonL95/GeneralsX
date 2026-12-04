#include "Ways.h"

#include "Dxso.h"
#include "GpuRun.h"

#include "RetailShader/Spirv.h"

#include <cstring>
#include <fstream>

namespace ShaderTrial
{
namespace
{

void save(const std::string &path, const std::string &text)
{
	std::ofstream(path) << text;
}

std::vector<VertexAttribute> ownAttributes(const RetailShader::Interface &vertex)
{
	std::vector<VertexAttribute> attributes;
	for (const auto &input : vertex.inputs)
		attributes.push_back({input.location, attributeLocation(input.usage, input.usageIndex)});
	return attributes;
}

std::vector<uint8_t> libraryConstants(const ConstantBlock &block, const Capture &capture)
{
	RetailShader::Constants constants;
	std::memcpy(constants.c, block.c, sizeof(constants.c));
	std::memcpy(constants.b, block.b, sizeof(constants.b));
	constants.setAlphaTest(capture.alphaTest != 0, RetailShader::CompareFunction::GreaterEqual, capture.alphaRef);
	const auto *bytes = reinterpret_cast<const uint8_t *>(&constants);
	return {bytes, bytes + sizeof(constants)};
}

enum class OwnRoute
{
	Vulkan,
	MetalThroughSpirv,
	MetalDirect
};

std::optional<RetailShader::Translation> ownTranslation(const std::vector<uint32_t> &tokens, OwnRoute route,
	std::string &error)
{
	RetailShader::Options options;
	switch (route)
	{
		case OwnRoute::Vulkan: return RetailShader::translateToSpirv(tokens, options, error);
		case OwnRoute::MetalThroughSpirv: return RetailShader::translateToMslThroughSpirv(tokens, options, error);
		case OwnRoute::MetalDirect: break;
	}
	options.language = RetailShader::Language::Msl;
	return RetailShader::translate(tokens, options, error);
}

std::optional<GpuProgram> ownProgram(const Capture &capture, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, OwnRoute route, const std::string &folder, std::string &error)
{
	const auto vertex = ownTranslation(capture.vs, route, error);
	if (!vertex)
		return std::nullopt;
	const auto pixel = ownTranslation(capture.ps, route, error);
	if (!pixel)
		return std::nullopt;
	const bool metal = route != OwnRoute::Vulkan;
	const std::string extension = metal ? ".metal" : ".glsl";
	const std::string prefix = folder + (route == OwnRoute::MetalDirect ? "/own-direct" : "/own");
	save(prefix + "-vs" + extension, vertex->text);
	save(prefix + "-ps" + extension, pixel->text);
	GpuProgram program;
	program.attributes = ownAttributes(vertex->interface);
	program.crop = std::array<float, 4>{vsConstants.viewport[0], vsConstants.viewport[1], vsConstants.viewport[2],
		vsConstants.viewport[3]};
	program.buffers.push_back({true, false, RetailShader::glslVertexConstantBinding, RetailShader::mslVertexConstantBuffer, 0,
		libraryConstants(vsConstants, capture)});
	program.buffers.push_back({false, true, RetailShader::glslPixelConstantBinding, 0, RetailShader::mslPixelConstantBuffer,
		libraryConstants(psConstants, capture)});
	program.samplerSpirvBase = RetailShader::glslPixelTextureBinding;
	program.vertexEntry = vertex->entry;
	program.pixelEntry = pixel->entry;
	if (metal)
	{
		program.vertexMsl = vertex->text;
		program.pixelMsl = pixel->text;
		return program;
	}
	program.vertexSpirv = vertex->spirv;
	program.pixelSpirv = pixel->spirv;
	return program;
}

}

std::vector<std::string> wayNames()
{
	return {"own-metal", "own-vulkan", "own-metal-direct", "dxso-vulkan", "dxso-metal"};
}

std::optional<Frame> runWay(const std::string &way, const Capture &capture, const Shader &vs, const Shader &ps,
	const ConstantBlock &vsConstants, const ConstantBlock &psConstants, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error)
{
	std::optional<GpuProgram> program;
	const bool metal = way.find("metal") != std::string::npos;
	if (way == "own-vulkan")
		program = ownProgram(capture, vsConstants, psConstants, OwnRoute::Vulkan, folder, error);
	else if (way == "own-metal")
		program = ownProgram(capture, vsConstants, psConstants, OwnRoute::MetalThroughSpirv, folder, error);
	else if (way == "own-metal-direct")
		program = ownProgram(capture, vsConstants, psConstants, OwnRoute::MetalDirect, folder, error);
	else
		program = dxsoProgram(capture, vs, ps, vsConstants, metal, folder, error);
	if (!program)
		return std::nullopt;
	return metal ? renderMetal(capture, *program, vsConstants, psConstants, width, height, error)
		: renderVulkan(capture, *program, vsConstants, psConstants, width, height, error);
}

}
