#include "Ways.h"

#include "Dxso.h"
#include "GpuRun.h"
#include "Spirv.h"

#include "RetailShader/Translator.h"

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

std::optional<GpuProgram> ownProgram(const Capture &capture, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, bool metal, const std::string &folder, std::string &error)
{
	RetailShader::Options options;
	options.language = metal ? RetailShader::Language::Msl : RetailShader::Language::Glsl;
	const auto vertex = RetailShader::translate(capture.vs, options, error);
	if (!vertex)
		return std::nullopt;
	const auto pixel = RetailShader::translate(capture.ps, options, error);
	if (!pixel)
		return std::nullopt;
	const std::string extension = metal ? ".metal" : ".glsl";
	save(folder + "/own-vs" + extension, vertex->text);
	save(folder + "/own-ps" + extension, pixel->text);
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
	auto vertexSpirv = compileGlsl(vertex->text, false, error);
	if (!vertexSpirv)
		return std::nullopt;
	auto pixelSpirv = compileGlsl(pixel->text, true, error);
	if (!pixelSpirv)
		return std::nullopt;
	program.vertexSpirv = std::move(*vertexSpirv);
	program.pixelSpirv = std::move(*pixelSpirv);
	return program;
}

}

std::vector<std::string> wayNames()
{
	return {"own-metal", "own-vulkan", "dxso-vulkan", "dxso-metal"};
}

std::optional<Frame> runWay(const std::string &way, const Capture &capture, const Shader &vs, const Shader &ps,
	const ConstantBlock &vsConstants, const ConstantBlock &psConstants, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error)
{
	std::optional<GpuProgram> program;
	const bool metal = way.ends_with("metal");
	if (way.starts_with("own"))
		program = ownProgram(capture, vsConstants, psConstants, metal, folder, error);
	else
		program = dxsoProgram(capture, vs, ps, vsConstants, metal, folder, error);
	if (!program)
		return std::nullopt;
	return metal ? renderMetal(capture, *program, vsConstants, psConstants, width, height, error)
		: renderVulkan(capture, *program, vsConstants, psConstants, width, height, error);
}

}
