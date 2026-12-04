#include "RetailShader/Msl.h"

#include <spirv_msl.hpp>

#include <exception>

namespace RetailShader
{

std::optional<MslShader> mslFromSpirv(std::span<const uint32_t> spirv, const MslOptions &options, std::string &error)
{
	try
	{
		spirv_cross::CompilerMSL compiler(spirv.data(), spirv.size());
		auto msl = compiler.get_msl_options();
		msl.platform = spirv_cross::CompilerMSL::Options::macOS;
		msl.set_msl_version(2, 3);
		msl.enable_point_size_builtin = false;
		compiler.set_msl_options(msl);
		const auto model = options.pixel ? spv::ExecutionModelFragment : spv::ExecutionModelVertex;
		for (const auto &resource : options.resources)
		{
			spirv_cross::MSLResourceBinding binding;
			binding.stage = model;
			binding.desc_set = resource.push ? spirv_cross::kPushConstDescSet : resource.set;
			binding.binding = resource.push ? spirv_cross::kPushConstBinding : resource.binding;
			binding.msl_buffer = resource.index;
			binding.msl_texture = resource.index;
			binding.msl_sampler = resource.index;
			compiler.add_msl_resource_binding(binding);
		}
		MslShader shader;
		shader.text = compiler.compile();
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
