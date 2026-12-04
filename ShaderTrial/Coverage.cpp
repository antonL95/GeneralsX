#include "CoverageMetal.h"

#include "RetailShader/Spirv.h"
#include "retailfx.h"

#include <spirv-tools/libspirv.hpp>

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace
{

struct Program
{
	std::string name;
	std::vector<uint32_t> tokens;
};

struct Tally
{
	unsigned shaders = 0;
	unsigned translated = 0;
	unsigned spirv = 0;
	unsigned valid = 0;
	unsigned cross = 0;
	unsigned clip = 0;
};

std::vector<uint8_t> readFile(const std::filesystem::path &path)
{
	std::ifstream stream(path, std::ios::binary);
	return std::vector<uint8_t>(std::istreambuf_iterator<char>(stream), {});
}

bool isShader(const std::vector<uint32_t> &tokens)
{
	if (tokens.size() < 2)
		return false;
	const uint32_t kind = tokens[0] >> 16;
	return (kind == 0xfffe || kind == 0xffff) && ((tokens[0] >> 8) & 0xffu) >= 1 && ((tokens[0] >> 8) & 0xffu) <= 3;
}

std::vector<Program> programsOf(const std::filesystem::path &path)
{
	std::vector<Program> programs;
	const auto bytes = readFile(path);
	const std::string stem = path.stem().string();
	if (path.extension() != ".fxo")
	{
		programs.push_back({stem, RetailShader::tokensFromBytes(bytes)});
		return programs;
	}
	std::string error;
	const auto effect = RetailFX::parse(bytes, error);
	if (!effect)
	{
		std::printf("effect\t%s\tparse failed: %s\n", stem.c_str(), error.c_str());
		return programs;
	}
	std::vector<const std::vector<uint8_t> *> objects;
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
			programs.push_back({stem + "#" + std::to_string(index), std::move(tokens)});
		++index;
	}
	return programs;
}

std::string firstLine(const std::string &text)
{
	return text.substr(0, std::min(text.find('\n'), size_t(240)));
}

}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: retail_shader_coverage <dump folder> <output folder>\n");
		return 2;
	}
	const std::filesystem::path dump = argv[1], output = argv[2];
	std::filesystem::create_directories(output / "glsl");
	std::vector<std::filesystem::path> files;
	for (const auto &entry : std::filesystem::directory_iterator(dump))
		files.push_back(entry.path());
	std::sort(files.begin(), files.end());
	spvtools::SpirvTools validator(SPV_ENV_VULKAN_1_3);
	std::map<std::string, Tally> tallies;
	std::map<std::string, unsigned> reasons;
	unsigned failing = 0;
	for (const auto &file : files)
		for (const auto &program : programsOf(file))
		{
			std::string error;
			const auto shader = RetailShader::decode(program.tokens, error);
			if (!shader)
			{
				std::printf("fail\t%s\tdecode\t%s\n", program.name.c_str(), error.c_str());
				++failing;
				continue;
			}
			const std::string model = std::string(shader->pixel ? "ps_" : "vs_") + std::to_string(shader->major) + "_" +
				std::to_string(shader->minor);
			auto &tally = tallies[model];
			++tally.shaders;
			std::string spirvError;
			const auto spirv = RetailShader::translateToSpirv(program.tokens, RetailShader::Options{}, spirvError);
			const auto fail = [&](const char *stage, const std::string &message) {
				std::printf("fail\t%s\t%s\t%s\t%s\n", program.name.c_str(), model.c_str(), stage, firstLine(message).c_str());
				++reasons[model + " " + stage];
			};
			if (!spirv)
			{
				fail("translate", spirvError);
				++failing;
				continue;
			}
			++tally.translated;
			++tally.spirv;
			bool ok = true;
			std::string glslName = program.name;
			std::replace(glslName.begin(), glslName.end(), '#', '_');
			std::ofstream(output / "glsl" / (glslName + (shader->pixel ? ".frag" : ".vert"))) << spirv->text;
			std::string message;
			validator.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
				if (message.empty())
					message = text;
			});
			if (validator.Validate(spirv->spirv))
				++tally.valid;
			else
			{
				fail("spirv-val", message);
				ok = false;
			}
			std::string stageError;
			const auto cross = RetailShader::mslFromSpirv(spirv->spirv, RetailShader::mslContract(spirv->interface), stageError);
			if (cross && ShaderTrial::compileMsl(cross->text, stageError))
				++tally.cross;
			else
			{
				fail("msl-cross", stageError);
				ok = false;
			}
			if (!shader->pixel)
			{
				RetailShader::Options clipOptions;
				clipOptions.clipPlanes = true;
				std::string clipError;
				const auto clip = RetailShader::translateToSpirv(program.tokens, clipOptions, clipError);
				std::string clipMessage;
				validator.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
					if (clipMessage.empty())
						clipMessage = text;
				});
				const auto clipCross = clip && validator.Validate(clip->spirv)
					? RetailShader::mslFromSpirv(clip->spirv, RetailShader::mslContract(clip->interface), clipError)
					: std::nullopt;
				if (clipCross && clipCross->text.find("[[clip_distance]]") != std::string::npos &&
					ShaderTrial::compileMsl(clipCross->text, clipError))
					++tally.clip;
				else
				{
					fail("clip", clipError.empty() ? (clipMessage.empty() ? std::string("no clip distance output") : clipMessage) : clipError);
					ok = false;
				}
			}
			if (!ok)
				++failing;
		}
	Tally total;
	for (const auto &[model, tally] : tallies)
	{
		std::printf("model\t%s\tshaders=%u\ttranslated=%u\tspirv=%u\tspirv-val=%u\tmsl=%u\tclip=%u\n", model.c_str(),
			tally.shaders, tally.translated, tally.spirv, tally.valid, tally.cross, tally.clip);
		total.shaders += tally.shaders;
		total.translated += tally.translated;
		total.spirv += tally.spirv;
		total.valid += tally.valid;
		total.cross += tally.cross;
		total.clip += tally.clip;
	}
	for (const auto &[reason, count] : reasons)
		std::printf("reason\t%u\t%s\n", count, reason.c_str());
	std::printf("total\tshaders=%u\ttranslated=%u\tspirv=%u\tspirv-val=%u\tmsl=%u\tclip=%u\tfailing=%u\n",
		total.shaders, total.translated, total.spirv, total.valid, total.cross, total.clip, failing);
	return failing ? 1 : 0;
}
