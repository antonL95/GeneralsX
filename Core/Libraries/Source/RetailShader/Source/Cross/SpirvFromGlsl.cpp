#include "RetailShader/Spirv.h"

#include <glslang/Public/ResourceLimits.h>
#include <glslang/Public/ShaderLang.h>
#include <glslang/SPIRV/GlslangToSpv.h>

namespace RetailShader
{
namespace
{

bool initialized()
{
	static const bool ready = glslang::InitializeProcess();
	return ready;
}

}

std::optional<std::vector<uint32_t>> spirvFromGlsl(const std::string &glsl, bool pixel, std::string &error)
{
	if (!initialized())
	{
		error = "glslang did not initialize";
		return std::nullopt;
	}
	const EShLanguage stage = pixel ? EShLangFragment : EShLangVertex;
	const auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules);
	glslang::TShader shader(stage);
	const char *source = glsl.c_str();
	shader.setStrings(&source, 1);
	shader.setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100);
	shader.setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_0);
	shader.setEnvTarget(glslang::EShTargetSpv, glslang::EShTargetSpv_1_0);
	if (!shader.parse(GetDefaultResources(), 450, false, messages))
	{
		error = std::string("glslang: ") + shader.getInfoLog();
		return std::nullopt;
	}
	glslang::TProgram program;
	program.addShader(&shader);
	if (!program.link(messages))
	{
		error = std::string("glslang link: ") + program.getInfoLog();
		return std::nullopt;
	}
	glslang::SpvOptions options;
	options.disableOptimizer = true;
	std::vector<unsigned int> words;
	glslang::GlslangToSpv(*program.getIntermediate(stage), words, &options);
	return std::vector<uint32_t>(words.begin(), words.end());
}

std::optional<Translation> translateToSpirv(std::span<const uint32_t> tokens, const Options &options, std::string &error)
{
	auto translation = translate(tokens, options, error);
	if (!translation)
		return std::nullopt;
	if (!translation->spirv.empty())
		return translation;
	auto spirv = spirvFromGlsl(translation->text, translation->shaderInterface.pixel, error);
	if (!spirv)
		return std::nullopt;
	translation->spirv = std::move(*spirv);
	return translation;
}

bool finishWithSpirv(Translation &translation, bool pixel, std::string &error)
{
	if (!translation.spirv.empty())
		return true;
	auto spirv = spirvFromGlsl(translation.text, pixel, error);
	if (!spirv)
		return false;
	translation.spirv = std::move(*spirv);
	return true;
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
