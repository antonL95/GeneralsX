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

std::vector<uint8_t> libraryConstants(const ConstantBlock &block, const Capture &capture,
	const RetailShader::Interface &interface)
{
	RetailShader::Constants constants;
	std::memcpy(constants.c, block.c, sizeof(constants.c));
	for (unsigned index = 0; index < RetailShader::boolConstantCount; ++index)
		constants.setBool(index, block.b[index / 4][index % 4] != 0);
	constants.setAlphaTest(capture.alphaTest != 0, RetailShader::CompareFunction::GreaterEqual, capture.alphaRef);
	return constants.pack(RetailShader::uniformLayout(interface));
}

enum class OwnRoute
{
	Vulkan,
	MetalThroughSpirv
};

std::optional<RetailShader::Translation> ownTranslation(const std::vector<uint32_t> &tokens, OwnRoute route,
	RetailShader::SpirvWriter writer, std::string &error)
{
	RetailShader::Options options;
	options.spirvWriter = writer;
	if (route == OwnRoute::Vulkan)
		return RetailShader::translateToSpirv(tokens, options, error);
	return RetailShader::translateToMslThroughSpirv(tokens, options, error);
}

std::optional<GpuProgram> ownProgram(const Capture &capture, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, OwnRoute route, RetailShader::SpirvWriter writer, const std::string &folder,
	std::string &error)
{
	const auto vertex = ownTranslation(capture.vs, route, writer, error);
	if (!vertex)
		return std::nullopt;
	const auto pixel = ownTranslation(capture.ps, route, writer, error);
	if (!pixel)
		return std::nullopt;
	const bool metal = route != OwnRoute::Vulkan;
	const std::string extension = metal ? ".metal" : ".glsl";
	const std::string prefix = folder + (writer == RetailShader::SpirvWriter::Own ? "/writer" : "/own");
	save(prefix + "-vs" + extension, vertex->text);
	save(prefix + "-ps" + extension, pixel->text);
	GpuProgram program;
	program.attributes = ownAttributes(vertex->shaderInterface);
	program.crop = std::array<float, 4>{vsConstants.viewport[0], vsConstants.viewport[1], vsConstants.viewport[2],
		vsConstants.viewport[3]};
	program.buffers.push_back({true, false, RetailShader::glslVertexConstantBinding, RetailShader::mslVertexConstantBuffer, 0,
		libraryConstants(vsConstants, capture, vertex->shaderInterface)});
	program.buffers.push_back({false, true, RetailShader::glslPixelConstantBinding, 0, RetailShader::mslPixelConstantBuffer,
		libraryConstants(psConstants, capture, pixel->shaderInterface)});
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
#ifdef __APPLE__
	return {"own-metal", "own-vulkan", "writer-metal", "writer-vulkan", "dxso-vulkan", "dxso-metal"};
#else
	return {"own-vulkan", "writer-vulkan", "dxso-vulkan"};
#endif
}

std::optional<Frame> runWay(const std::string &way, const Capture &capture, const Shader &vs, const Shader &ps,
	const ConstantBlock &vsConstants, const ConstantBlock &psConstants, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error)
{
	std::optional<GpuProgram> program;
	const bool metal = way.ends_with("metal");
	const auto writer = way.starts_with("writer-") ? RetailShader::SpirvWriter::Own : RetailShader::SpirvWriter::Glslang;
	if (way == "own-vulkan" || way == "writer-vulkan")
		program = ownProgram(capture, vsConstants, psConstants, OwnRoute::Vulkan, writer, folder, error);
	else if (way == "own-metal" || way == "writer-metal")
		program = ownProgram(capture, vsConstants, psConstants, OwnRoute::MetalThroughSpirv, writer, folder, error);
	else
		program = dxsoProgram(capture, vs, ps, vsConstants, metal, folder, error);
	if (!program)
		return std::nullopt;
	return metal ? renderMetal(capture, *program, vsConstants, psConstants, width, height, error)
		: renderVulkan(capture, *program, vsConstants, psConstants, width, height, error);
}

}
