#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace ShaderTrial
{

struct DumpProgram
{
	std::string name;
	std::vector<uint32_t> tokens;
};

std::vector<DumpProgram> programsOf(const std::filesystem::path &path);
std::vector<std::filesystem::path> dumpFiles(const std::filesystem::path &folder);

}
