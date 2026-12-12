#include "RetailShader/Msl.h"
#include "RetailShader/Spirv.h"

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
		const auto model = options.compute ? spv::ExecutionModelGLCompute :
			(options.pixel ? spv::ExecutionModelFragment : spv::ExecutionModelVertex);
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

std::optional<Translation> translateToSpirv(std::span<const uint32_t> tokens, const Options &options, std::string &error)
{
	Options own = options;
	own.spirvWriter = SpirvWriter::Own;
	auto translation = translate(tokens, own, error);
	if (!translation)
		return std::nullopt;
	if (translation->spirv.empty())
	{
		error = "shader translation produced no SPIR-V";
		return std::nullopt;
	}
	return translation;
}

bool finishWithSpirv(Translation &translation, bool, std::string &error)
{
	if (!translation.spirv.empty())
		return true;
	error = "shader translation produced no SPIR-V";
	return false;
}

MslOptions mslContract(const Interface &shaderInterface)
{
	return mslContract(shaderInterface.pixel, textureSlotMask(shaderInterface));
}

std::optional<Translation> translateToMslThroughSpirv(std::span<const uint32_t> tokens, const Options &options,
	std::string &error)
{
	auto translation = translateToSpirv(tokens, options, error);
	if (!translation)
		return std::nullopt;
	const auto msl = mslFromSpirv(translation->spirv, mslContract(translation->shaderInterface), error);
	if (!msl)
		return std::nullopt;
	translation->text = msl->text;
	translation->entry = msl->entry;
	return translation;
}

}
