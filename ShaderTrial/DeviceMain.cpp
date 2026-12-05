#include "DeviceCheck.h"

#include "RetailShader/Bytecode.h"
#include "RetailShader/Spirv.h"
#include "retailfx.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <string_view>
#include <vector>

namespace
{

std::vector<std::uint8_t> readFile(const std::filesystem::path &path)
{
	std::ifstream stream(path, std::ios::binary);
	return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(stream), {});
}

bool isShader(const std::vector<std::uint32_t> &tokens)
{
	if (tokens.size() < 2)
		return false;
	const std::uint32_t kind = tokens[0] >> 16;
	return (kind == 0xfffe || kind == 0xffff) && ((tokens[0] >> 8) & 0xffu) >= 1 && ((tokens[0] >> 8) & 0xffu) <= 3;
}

std::vector<std::pair<std::string, std::vector<std::uint32_t>>> programsOf(const std::filesystem::path &path)
{
	std::vector<std::pair<std::string, std::vector<std::uint32_t>>> programs;
	const auto bytes = readFile(path);
	const std::string stem = path.stem().string();
	if (path.extension() != ".fxo")
	{
		programs.emplace_back(stem, RetailShader::tokensFromBytes(bytes));
		return programs;
	}
	std::string error;
	const auto effect = RetailFX::parse(bytes, error);
	if (!effect)
		return programs;
	std::vector<const std::vector<std::uint8_t> *> objects;
	for (const auto &object : effect->objects)
		objects.push_back(&object);
	for (const auto &technique : effect->techniques)
		for (const auto &pass : technique.passes)
			for (const auto &state : pass.states)
				if ((state.operation == 146 || state.operation == 147) &&
					state.resourceUsage == RetailFX::ResourceUsage::Program)
					objects.push_back(&state.resource);
	unsigned index = 0;
	for (const auto *object : objects)
	{
		if (object->size() < 8 || object->size() % 4)
			continue;
		auto tokens = RetailShader::tokensFromBytes(*object);
		if (isShader(tokens))
			programs.emplace_back(stem + "#" + std::to_string(index), std::move(tokens));
		++index;
	}
	return programs;
}

}

int main(int argc, char **argv)
{
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Glslang;
	if (argc > 1 && std::string_view(argv[1]) == "--own-writer")
	{
		options.spirvWriter = RetailShader::SpirvWriter::Own;
		--argc;
		++argv;
	}
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: retail_shader_device [--own-writer] <dump folder> [capture folder]\n");
		return 2;
	}
	ShaderTrial::DeviceCheck check;
	check.setOptions(options);
	std::string error;
	if (!check.open(error))
	{
		std::fprintf(stderr, "no render device: %s\n", error.c_str());
		return 2;
	}
	std::vector<std::filesystem::path> files;
	for (const auto &entry : std::filesystem::directory_iterator(argv[1]))
		files.push_back(entry.path());
	std::sort(files.begin(), files.end());
	unsigned programs = 0, created = 0, vertices = 0, clips = 0;
	for (const auto &file : files)
		for (const auto &[name, tokens] : programsOf(file))
		{
			++programs;
			const auto translation = RetailShader::translateToSpirv(tokens, options, error);
			if (!translation)
			{
				std::printf("fail\t%s\ttranslate\t%s\n", name.c_str(), error.c_str());
				continue;
			}
			if (check.shader(*translation, name))
				++created;
			if (translation->shaderInterface.pixel)
				continue;
			++vertices;
			RetailShader::Options clipOptions = options;
			clipOptions.clipPlanes = true;
			const auto clip = RetailShader::translateToSpirv(tokens, clipOptions, error);
			if (clip && check.shader(*clip, name + " clip"))
				++clips;
			else if (!clip)
				std::printf("fail\t%s\tclip\t%s\n", name.c_str(), error.c_str());
		}
	for (const auto &file : files)
		if (file.extension() == ".fxo")
			check.effect(file);
	if (argc > 2)
		check.fixedCaptures(argv[2]);
	const bool drawn = check.missingInputDraw();
	const bool post = check.postPasses();
	const bool integers = check.integerInputDraws();
	const bool builder = check.builderDraw();
	const bool repeated = check.repeatPassPipelines();
	const auto &counts = check.counts();
	std::printf("device\twriter=%s\tprograms=%u\tcreated=%u\tclip=%u/%u\tunique=%u\tpipelines=%u\tfixed-keys=%u\tpost-passes=%u\tprecision-decorations=%u\tfailures=%u\tmissing-input-draw=%s\tpost-copy-draw=%s\tinteger-input-draws=%s\tbuilder-draw=%s\n",
		options.spirvWriter == RetailShader::SpirvWriter::Own ? "own" : "glslang", programs, created, clips, vertices, counts.shaders, counts.pipelines, counts.fixedKeys, counts.postPasses, counts.precisionDecorations, counts.failures,
		drawn ? "ok" : "fail", post ? "ok" : "fail", integers ? "ok" : "fail", builder ? ("ok " + std::to_string(check.builderPixels()) + " kept").c_str() : "fail");
	return counts.failures || counts.precisionDecorations || created != programs || clips != vertices || !drawn || !post || !integers || !builder || !repeated ? 1 : 0;
}
