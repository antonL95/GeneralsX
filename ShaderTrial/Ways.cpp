#include "Ways.h"

#include "Dxso.h"
#include "GpuRun.h"
#include "Spirv.h"

#include <fstream>

namespace ShaderTrial
{
namespace
{

void save(const std::string &path, const std::string &text)
{
	std::ofstream(path) << text;
}

std::vector<VertexAttribute> ownAttributes(const Shader &vs)
{
	std::vector<VertexAttribute> attributes;
	for (const auto &instruction : vs.code)
		if (instruction.opcode == OpDcl && instruction.destination.type == RegInput)
		{
			const unsigned location = attributeLocation(instruction.usage, instruction.usageIndex);
			attributes.push_back({location, location});
		}
	return attributes;
}

std::optional<GpuProgram> ownProgram(const Shader &vs, const Shader &ps, bool metal, const std::string &folder,
	std::string &error)
{
	GpuProgram program;
	program.attributes = ownAttributes(vs);
	const auto dialect = metal ? Dialect::Msl : Dialect::Glsl;
	const auto vertex = translate(vs, dialect, error);
	if (!vertex)
		return std::nullopt;
	const auto pixel = translate(ps, dialect, error);
	if (!pixel)
		return std::nullopt;
	const std::string extension = metal ? ".metal" : ".glsl";
	save(folder + "/own-vs" + extension, *vertex);
	save(folder + "/own-ps" + extension, *pixel);
	if (metal)
	{
		program.vertexEntry = "vmain";
		program.pixelEntry = "fmain";
		program.vertexMsl = *vertex;
		program.pixelMsl = *pixel;
		return program;
	}
	program.vertexEntry = program.pixelEntry = "main";
	auto vertexSpirv = compileGlsl(*vertex, false, error);
	if (!vertexSpirv)
		return std::nullopt;
	auto pixelSpirv = compileGlsl(*pixel, true, error);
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
		program = ownProgram(vs, ps, metal, folder, error);
	else
		program = dxsoProgram(capture, vs, ps, vsConstants, metal, folder, error);
	if (!program)
		return std::nullopt;
	return metal ? renderMetal(capture, *program, vsConstants, psConstants, width, height, error)
		: renderVulkan(capture, *program, vsConstants, psConstants, width, height, error);
}

}
