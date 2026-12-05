#include "Census.h"

#include "Effects.h"
#include "RetailShader/Translator.h"

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>

namespace ShaderTrial
{

using namespace RetailShader;

namespace
{

bool shaderEntry(const std::string &name)
{
	const auto dot = name.rfind('.');
	if (dot == std::string::npos)
		return false;
	std::string extension = name.substr(dot);
	for (auto &c : extension)
		c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
	return extension == ".fx" || extension == ".fxo" || extension == ".vso" || extension == ".pso" ||
		extension == ".vsh" || extension == ".psh";
}

void writeGlsl(const std::string &name, unsigned index, bool pixel, const std::string &text)
{
	const char *folder = std::getenv("CENSUS_GLSL_DIR");
	if (!folder)
		return;
	std::string file = name + "_" + std::to_string(index);
	for (auto &c : file)
		if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_')
			c = '_';
	std::ofstream(std::string(folder) + "/" + file + (pixel ? ".frag" : ".vert")) << text;
}

uint64_t fnv(const std::vector<uint8_t> &bytes)
{
	uint64_t hash = 1469598103934665603ull;
	for (const auto byte : bytes)
		hash = (hash ^ byte) * 1099511628211ull;
	return hash;
}

}

int runCensus(const std::vector<std::pair<std::string, BigArchive>> &archives)
{
	std::set<uint64_t> analysed;
	std::map<std::string, std::map<std::string, unsigned>> opcodesByModel;
	std::map<std::string, unsigned> shadersByModel;
	std::map<std::string, unsigned> acceptedByModel;
	std::map<std::string, unsigned> translatedByModel;
	std::map<std::string, unsigned> ownByModel;
	std::map<std::string, unsigned> ownRefusals;
	const auto ownWriter = [&](const Shader &shader, const std::string &model, const std::string &where) {
		std::string ownError;
		const Options ownOptions{.spirvWriter = SpirvWriter::Own};
		bool accepted = translate(shader, ownOptions, ownError).has_value();
		if (accepted && !shader.pixel)
		{
			const Options clipOptions{.clipPlanes = true, .spirvWriter = SpirvWriter::Own};
			accepted = translate(shader, clipOptions, ownError).has_value();
			if (!accepted)
				ownError = "clip planes: " + ownError;
		}
		if (accepted)
			++ownByModel[model];
		else
		{
			++ownRefusals[model + " " + ownError];
			std::printf("own-refused\t%s\t%s\t%s\n", model.c_str(), where.c_str(), ownError.c_str());
		}
	};
	std::map<std::string, unsigned> translationFailures;
	unsigned relativeShaders = 0, flowShaders = 0, failures = 0;
	unsigned maxConstant = 0, maxTemp = 0;
	std::set<std::string> sourceModifiers;
	for (const auto &[archiveName, archive] : archives)
	{
		for (const auto &member : archive.members())
		{
			if (!shaderEntry(member.name))
				continue;
			const auto bytes = archive.read(member.name);
			const auto hash = fnv(*bytes);
			std::printf("entry\t%s\t%s\t%u\t%016llx\n", archiveName.c_str(), member.name.c_str(), member.size,
				static_cast<unsigned long long>(hash));
			if (!analysed.insert(hash).second)
				continue;
			const std::string extension = member.name.size() >= 4 ? member.name.substr(member.name.size() - 4) : "";
			if (extension == ".vso" || extension == ".pso")
			{
				std::string error;
				const auto shader = decode(tokensOf(*bytes), error);
				std::string model = "d3d8 decode failed";
				bool translated = false;
				if (shader)
				{
					model = std::string("d3d8 ") + (shader->pixel ? "ps_" : "vs_") + std::to_string(shader->major) + "_" +
						std::to_string(shader->minor);
					const Options options{.spirvWriter = SpirvWriter::Glslang};
					const auto glsl = translate(*shader, options, error);
					translated = glsl.has_value();
					if (glsl)
						ownWriter(*shader, model, archiveName + "_" + member.name);
					if (glsl)
						writeGlsl(archiveName + "_" + member.name, 0, shader->pixel, glsl->text);
				}
				++shadersByModel[model];
				if (translated)
					++translatedByModel[model];
				else
					++translationFailures[model + " " + error];
				continue;
			}
			if (extension != ".fxo")
				continue;
			std::string error;
			const auto effect = RetailFX::parse(*bytes, error);
			if (!effect)
			{
				std::printf("effect\t%s\tparse failed: %s\n", member.name.c_str(), error.c_str());
				++failures;
				continue;
			}
			unsigned shaders = 0;
			std::vector<const std::vector<uint8_t> *> programs;
			for (const auto &object : effect->objects)
				programs.push_back(&object);
			for (const auto &technique : effect->techniques)
				for (const auto &pass : technique.passes)
					for (const auto &state : pass.states)
						if ((state.operation == 146 || state.operation == 147) &&
							state.resourceUsage == RetailFX::ResourceUsage::Program)
							programs.push_back(&state.resource);
			for (const auto *program : programs)
			{
				const auto &object = *program;
				if (object.size() < 8 || object.size() % 4)
					continue;
				const auto tokens = tokensOf(object);
				const uint32_t kind = tokens[0] >> 16;
				if ((kind != 0xfffe && kind != 0xffff) || ((tokens[0] >> 8) & 0xffu) > 3)
					continue;
				const auto shader = decode(tokens, error);
				if (!shader)
				{
					std::printf("shader\t%s\tdecode failed: %s\n", member.name.c_str(), error.c_str());
					++failures;
					continue;
				}
				++shaders;
				const std::string model = std::string(shader->pixel ? "ps_" : "vs_") + std::to_string(shader->major) +
					"_" + std::to_string(shader->minor);
				++shadersByModel[model];
				if (RetailFX::readProgram(object, !shader->pixel))
					++acceptedByModel[model];
				std::string glslError;
				const Options options{.spirvWriter = SpirvWriter::Glslang};
				const auto glslText = translate(*shader, options, glslError);
				const bool glsl = glslText.has_value();
				if (glslText)
					writeGlsl(archiveName + "_" + member.name, shaders, shader->pixel, glslText->text);
				if (glsl)
				{
					++translatedByModel[model];
					ownWriter(*shader, model, archiveName + "_" + member.name + "#" + std::to_string(shaders));
				}
				else
					++translationFailures[model + " " + glslError];
				bool relative = false, flow = false;
				for (const auto &instruction : shader->code)
				{
					std::string name = opcodeName(instruction.opcode);
					if (instruction.opcode == OpDcl)
						continue;
					++opcodesByModel[model][name];
					if (instruction.opcode >= OpRep && instruction.opcode <= OpBreakc)
						flow = true;
					if (instruction.hasDestination && instruction.destination.type == RegTemp)
						maxTemp = std::max(maxTemp, instruction.destination.index);
					if (instruction.hasDestination && (instruction.destination.shift || instruction.destination.partial))
						sourceModifiers.insert("dst shift or pp");
					for (const auto &source : instruction.sources)
					{
						relative = relative || source.relative;
						if (source.type == RegConst)
							maxConstant = std::max(maxConstant, source.index);
						if (source.modifier)
							sourceModifiers.insert(model + " srcmod " + std::to_string(source.modifier));
					}
				}
				relativeShaders += relative;
				flowShaders += flow;
			}
			std::printf("effect\t%s\t%s\t%u shaders\n", archiveName.c_str(), member.name.c_str(), shaders);
		}
	}
	for (const auto &[model, count] : shadersByModel)
		std::printf("model\t%s\t%u shaders\t%u accepted by retailfxprogram\t%u translated\n", model.c_str(), count,
			acceptedByModel[model], translatedByModel[model]);
	for (const auto &[reason, count] : translationFailures)
		std::printf("untranslated\t%u\t%s\n", count, reason.c_str());
	for (const auto &[model, count] : translatedByModel)
		std::printf("own-writer\t%s\t%u of %u translated shaders\n", model.c_str(), ownByModel[model], count);
	for (const auto &[reason, count] : ownRefusals)
		std::printf("own-refusal\t%u\t%s\n", count, reason.c_str());
	for (const auto &[model, opcodes] : opcodesByModel)
	{
		std::printf("opcodes\t%s", model.c_str());
		for (const auto &[name, count] : opcodes)
			std::printf("\t%s=%u", name.c_str(), count);
		std::printf("\n");
	}
	for (const auto &modifier : sourceModifiers)
		std::printf("modifier\t%s\n", modifier.c_str());
	std::printf("summary\trelative=%u flow=%u maxConstant=%u maxTemp=%u failures=%u\n",
		relativeShaders, flowShaders, maxConstant, maxTemp, failures);
	return failures ? 1 : 0;
}

}
