#include "Msl.h"

#include <spirv_cross/spirv_msl.hpp>

#include <exception>

namespace ShaderTrial
{

std::optional<MslShader> spirvToMsl(const std::vector<uint32_t> &code, bool pixel, const std::vector<MslBinding> &bindings,
	std::string &error)
{
	try
	{
		spirv_cross::CompilerMSL compiler(code);
		auto options = compiler.get_msl_options();
		options.platform = spirv_cross::CompilerMSL::Options::macOS;
		options.set_msl_version(2, 3);
		options.enable_point_size_builtin = false;
		compiler.set_msl_options(options);
		const auto model = pixel ? spv::ExecutionModelFragment : spv::ExecutionModelVertex;
		for (const auto &binding : bindings)
		{
			spirv_cross::MSLResourceBinding resource;
			resource.stage = model;
			resource.desc_set = binding.push ? spirv_cross::kPushConstDescSet : 0;
			resource.binding = binding.push ? spirv_cross::kPushConstBinding : binding.binding;
			resource.msl_buffer = binding.index;
			resource.msl_texture = binding.index;
			resource.msl_sampler = binding.index;
			compiler.add_msl_resource_binding(resource);
		}
		MslShader shader;
		shader.source = compiler.compile();
		shader.entry = compiler.get_cleansed_entry_point_name("main", model);
		return shader;
	}
	catch (const std::exception &failure)
	{
		error = std::string("SPIRV-Cross: ") + failure.what();
		return std::nullopt;
	}
}

}
