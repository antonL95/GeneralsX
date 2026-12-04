#include "Census.h"

#include "Effects.h"
#include "Sm.h"

#include <cstdio>
#include <map>
#include <set>

namespace ShaderTrial
{

int runCensus(const BigArchive &archive)
{
	std::map<std::string, std::map<std::string, unsigned>> opcodesByModel;
	std::map<std::string, unsigned> shadersByModel;
	std::map<std::string, unsigned> acceptedByModel;
	unsigned relativeShaders = 0, flowShaders = 0, failures = 0;
	unsigned maxConstant = 0, maxTemp = 0;
	std::set<std::string> sourceModifiers;
	for (const auto &member : archive.members())
	{
		if (member.name.size() < 4 || member.name.substr(member.name.size() - 4) != ".fxo")
			continue;
		std::string error;
		const auto effect = loadEffect(archive, member.name, error);
		if (!effect)
		{
			std::printf("effect\t%s\tparse failed: %s\n", member.name.c_str(), error.c_str());
			++failures;
			continue;
		}
		unsigned shaders = 0;
		for (const auto &object : effect->objects)
		{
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
		std::printf("effect\t%s\t%u shaders\n", member.name.c_str(), shaders);
	}
	for (const auto &[model, count] : shadersByModel)
		std::printf("model\t%s\t%u shaders\t%u accepted by retailfxprogram\n", model.c_str(), count, acceptedByModel[model]);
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
