#include "Big.h"
#include "Census.h"
#include "Effects.h"
#include "Sm.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace
{

int dump(const ShaderTrial::BigArchive &archive, const char *effectName, const char *array, unsigned index)
{
	using namespace ShaderTrial;
	std::string error;
	const auto effect = loadEffect(archive, std::string("shaders\\compiled\\") + effectName, error);
	if (!effect)
	{
		std::fprintf(stderr, "%s\n", error.c_str());
		return 1;
	}
	const auto *bytes = arrayElement(*effect, array, index);
	if (!bytes)
		return 1;
	const auto shader = decode(tokensOf(*bytes), error);
	if (!shader)
	{
		std::fprintf(stderr, "%s\n", error.c_str());
		return 1;
	}
	const auto program = RetailFX::readProgram(*bytes, !shader->pixel);
	if (program)
	{
		for (const auto &binding : program->bindings)
			std::printf("binding %s bank=%u first=%u count=%u defaults=%zu\n", binding.name.c_str(), binding.bank,
				binding.first, binding.count, binding.defaults.size());
		for (const auto &binding : program->inputs)
			std::printf("preshader-input %s bank=%u first=%u count=%u\n", binding.name.c_str(), binding.bank,
				binding.first, binding.count);
		std::printf("preshader-instructions %zu floatReads %u+%u\n", program->instructions.size(),
			program->floatReads.first, program->floatReads.count);
	}
	else
		std::printf("rejected by retailfxprogram\n");
	std::fputs(disassemble(*shader).c_str(), stdout);
	return 0;
}

}

int main(int argc, char **argv)
{
	using namespace ShaderTrial;
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: %s census <archive>... | dump <archive> <effect> <array> <index>\n", argv[0]);
		return 2;
	}
	const std::string command = argv[1];
	std::string error;
	if (command == "census")
	{
		std::vector<std::pair<std::string, BigArchive>> archives;
		for (int i = 2; i < argc; ++i)
		{
			auto archive = BigArchive::open(argv[i], error);
			if (!archive)
			{
				std::fprintf(stderr, "%s: %s\n", argv[i], error.c_str());
				return 1;
			}
			archives.emplace_back(argv[i], std::move(*archive));
		}
		return runCensus(archives);
	}
	if (command == "dump" && argc == 6)
	{
		const auto archive = BigArchive::open(argv[2], error);
		if (!archive)
		{
			std::fprintf(stderr, "%s\n", error.c_str());
			return 1;
		}
		return dump(*archive, argv[3], argv[4], static_cast<unsigned>(std::atoi(argv[5])));
	}
	return 2;
}
