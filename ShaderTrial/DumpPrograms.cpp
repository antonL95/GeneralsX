#include "DumpPrograms.h"

#include "RetailShader/Bytecode.h"
#include "retailfx.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

namespace ShaderTrial
{

namespace
{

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

}

std::vector<DumpProgram> programsOf(const std::filesystem::path &path)
{
	std::vector<DumpProgram> programs;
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

std::vector<std::filesystem::path> dumpFiles(const std::filesystem::path &folder)
{
	std::vector<std::filesystem::path> files;
	for (const auto &entry : std::filesystem::directory_iterator(folder))
		files.push_back(entry.path());
	std::sort(files.begin(), files.end());
	return files;
}

}
