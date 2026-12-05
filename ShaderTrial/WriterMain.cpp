#include "DumpPrograms.h"
#include "SpirvReflect.h"

#include "RetailShader/Bytecode.h"
#include "RetailShader/Spirv.h"

#include <spirv-tools/libspirv.hpp>

#include <cinttypes>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace
{

enum class Mode
{
	Own,
	Twin,
	Negative
};

struct Tally
{
	unsigned programs = 0;
	unsigned own = 0;
	unsigned valid = 0;
	unsigned interface = 0;
};

std::string firstLine(const std::string &text)
{
	return text.substr(0, std::min(text.find('\n'), size_t(200)));
}

std::string hashText(const std::vector<uint32_t> &tokens)
{
	char buffer[20];
	std::snprintf(buffer, sizeof(buffer), "%016" PRIx64, RetailShader::bytecodeHash(tokens));
	return buffer;
}

bool validate(const std::vector<uint32_t> &words, std::string &message)
{
	for (const auto environment : {SPV_ENV_VULKAN_1_0, SPV_ENV_VULKAN_1_3})
	{
		spvtools::SpirvTools tools(environment);
		std::string first;
		tools.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
			if (first.empty())
				first = text;
		});
		if (!tools.Validate(words))
		{
			message = std::string(environment == SPV_ENV_VULKAN_1_0 ? "vulkan1.0: " : "vulkan1.3: ") + first;
			return false;
		}
	}
	return true;
}

std::string firstDifference(const std::string &a, const std::string &b)
{
	size_t start = 0;
	while (true)
	{
		const size_t endA = a.find('\n', start), endB = b.find('\n', start);
		const std::string lineA = a.substr(start, endA - start), lineB = b.substr(start, endB - start);
		if (lineA != lineB)
			return "own: " + lineA + " | glslang: " + lineB;
		if (endA == std::string::npos || endB == std::string::npos)
			return "length differs";
		start = endA + 1;
	}
}

}

int main(int argc, char **argv)
{
	if (argc < 2 || argc > 3)
	{
		std::fprintf(stderr, "usage: retail_shader_writer <dump folder> [own|twin|negative]\n");
		return 2;
	}
	Mode mode = Mode::Own;
	if (argc == 3)
	{
		const std::string name = argv[2];
		if (name == "twin")
			mode = Mode::Twin;
		else if (name == "negative")
			mode = Mode::Negative;
		else if (name != "own")
		{
			std::fprintf(stderr, "unknown mode %s\n", argv[2]);
			return 2;
		}
	}
	std::map<std::string, Tally> tallies;
	std::map<std::string, unsigned> unsupported;
	unsigned mismatches = 0;
	std::set<std::string> seen;
	for (const auto &file : ShaderTrial::dumpFiles(argv[1]))
		for (const auto &program : ShaderTrial::programsOf(file))
		{
			std::string error;
			const auto shader = RetailShader::decode(program.tokens, error);
			if (!shader)
				continue;
			const std::string hash = hashText(program.tokens);
			for (const bool clip : {false, true})
			{
				if (clip && shader->pixel)
					continue;
				const std::string model = std::string(shader->pixel ? "ps_" : "vs_") + std::to_string(shader->major) + "_" +
					std::to_string(shader->minor) + (clip ? "+clip" : "");
				if (!seen.insert(hash + model).second)
					continue;
				auto &tally = tallies[model];
				++tally.programs;
				RetailShader::Options reference;
				reference.clipPlanes = clip;
				std::string referenceError;
				const auto glslang = RetailShader::translateToSpirv(program.tokens, reference, referenceError);
				if (!glslang)
				{
					std::printf("mismatch\t%s\t%s\t%s\tglslang\t%s\n", hash.c_str(), model.c_str(), program.name.c_str(),
						firstLine(referenceError).c_str());
					++mismatches;
					continue;
				}
				RetailShader::Options candidate = reference;
				if (mode == Mode::Own)
					candidate.spirvWriter = RetailShader::SpirvWriter::Own;
				else if (mode == Mode::Negative)
					candidate.clipPlanes = !clip;
				std::string candidateError;
				const auto own = RetailShader::translateToSpirv(program.tokens, candidate, candidateError);
				if (!own)
				{
					++unsupported[model + "\t" + firstLine(candidateError)];
					continue;
				}
				++tally.own;
				std::string message;
				if (!validate(own->spirv, message))
				{
					std::printf("mismatch\t%s\t%s\t%s\tspirv-val\t%s\n", hash.c_str(), model.c_str(), program.name.c_str(),
						message.c_str());
					++mismatches;
					continue;
				}
				++tally.valid;
				const auto ownInterface = ShaderTrial::describeInterface(own->spirv, message);
				std::string referenceMessage;
				const auto referenceInterface = ShaderTrial::describeInterface(glslang->spirv, referenceMessage);
				if (!ownInterface || !referenceInterface)
				{
					std::printf("mismatch\t%s\t%s\t%s\treflect\t%s%s\n", hash.c_str(), model.c_str(), program.name.c_str(),
						message.c_str(), referenceMessage.c_str());
					++mismatches;
					continue;
				}
				if (*ownInterface != *referenceInterface)
				{
					std::printf("mismatch\t%s\t%s\t%s\tinterface\t%s\n", hash.c_str(), model.c_str(), program.name.c_str(),
						firstDifference(*ownInterface, *referenceInterface).c_str());
					++mismatches;
					continue;
				}
				++tally.interface;
			}
		}
	unsigned programs = 0, own = 0;
	for (const auto &[model, tally] : tallies)
	{
		std::printf("model\t%s\tprograms=%u\town=%u\tspirv-val=%u\tinterface=%u\n", model.c_str(), tally.programs, tally.own,
			tally.valid, tally.interface);
		programs += tally.programs;
		own += tally.own;
	}
	unsigned refused = 0;
	for (const auto &[reason, count] : unsupported)
	{
		std::printf("unsupported\t%u\t%s\n", count, reason.c_str());
		refused += count;
	}
	std::printf("total\tprograms=%u\town=%u\tunsupported=%u\tmismatches=%u\n", programs, own, refused, mismatches);
	return mismatches ? 1 : 0;
}
