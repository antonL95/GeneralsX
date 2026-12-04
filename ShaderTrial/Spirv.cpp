#include "Spirv.h"

#include <shaderc/shaderc.hpp>

namespace ShaderTrial
{

std::optional<std::vector<uint32_t>> compileGlsl(const std::string &source, bool pixel, std::string &error)
{
	shaderc::Compiler compiler;
	shaderc::CompileOptions options;
	options.SetTargetEnvironment(shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_2);
	options.SetOptimizationLevel(shaderc_optimization_level_performance);
	const auto result = compiler.CompileGlslToSpv(source, pixel ? shaderc_fragment_shader : shaderc_vertex_shader,
		pixel ? "own-ps.glsl" : "own-vs.glsl", options);
	if (result.GetCompilationStatus() != shaderc_compilation_status_success)
	{
		error = result.GetErrorMessage();
		return std::nullopt;
	}
	return std::vector<uint32_t>(result.cbegin(), result.cend());
}

}
