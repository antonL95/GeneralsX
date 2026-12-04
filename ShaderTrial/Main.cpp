#include "Big.h"
#include "Census.h"
#include "Effects.h"
#include "Sm.h"

#include <cstdio>
#include <cstdlib>
#include <string>

int main(int argc, char **argv)
{
	using namespace ShaderTrial;
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: %s census|dump <Shaders.big> [effect array index]\n", argv[0]);
		return 2;
	}
	const std::string command = argv[1];
	std::string error;
	const auto archive = BigArchive::open(argv[2], error);
	if (!archive)
	{
		std::fprintf(stderr, "%s\n", error.c_str());
		return 1;
	}
	if (command == "census")
		return runCensus(*archive);
	if (command == "dump" && argc == 6)
	{
		const auto effect = loadEffect(*archive, std::string("shaders\\compiled\\") + argv[3], error);
		if (!effect)
		{
			std::fprintf(stderr, "%s\n", error.c_str());
			return 1;
		}
		const auto *bytes = arrayElement(*effect, argv[4], static_cast<unsigned>(std::atoi(argv[5])));
		if (!bytes)
			return 1;
		const auto shader = decode(tokensOf(*bytes), error);
		if (!shader)
		{
			std::fprintf(stderr, "%s\n", error.c_str());
			return 1;
		}
		std::fputs(disassemble(*shader).c_str(), stdout);
		return 0;
	}
	return 2;
}
