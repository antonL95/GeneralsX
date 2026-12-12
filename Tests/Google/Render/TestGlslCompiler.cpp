#include "RetailShader/Spirv.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifndef GENERALSX_TEST_GLSLANG_VALIDATOR
#define GENERALSX_TEST_GLSLANG_VALIDATOR "glslangValidator"
#endif

namespace RetailShader
{

static std::optional<std::vector<uint32_t>> compileGlsl(const std::string &glsl, const char *suffix, std::string &error)
{
	static std::atomic<uint64_t> counter{0};
	const uint64_t id = ++counter;
	const std::filesystem::path dir = std::filesystem::temp_directory_path();
	const std::string stem = "gx-test-glsl-" + std::to_string(id);
	const std::filesystem::path src = dir / (stem + suffix);
	const std::filesystem::path out = dir / (stem + ".spv");
	const std::filesystem::path log = dir / (stem + ".log");
	{
		std::ofstream writer(src, std::ios::binary | std::ios::trunc);
		if (!writer)
		{
			error = "cannot write temporary GLSL file";
			return std::nullopt;
		}
		writer.write(glsl.data(), static_cast<std::streamsize>(glsl.size()));
	}
	const std::string command = std::string("\"") + GENERALSX_TEST_GLSLANG_VALIDATOR +
		"\" -V --target-env vulkan1.0 -o \"" + out.string() + "\" \"" + src.string() + "\" > \"" + log.string() + "\" 2>&1";
	const int status = std::system(command.c_str());
	std::error_code ec;
	std::filesystem::remove(src, ec);
	if (status != 0)
	{
		std::ifstream errFile(log);
		std::string details((std::istreambuf_iterator<char>(errFile)), std::istreambuf_iterator<char>());
		std::filesystem::remove(out, ec);
		std::filesystem::remove(log, ec);
		error = "glslangValidator failed: " + details;
		return std::nullopt;
	}
	std::filesystem::remove(log, ec);
	std::ifstream reader(out, std::ios::binary | std::ios::ate);
	if (!reader)
	{
		std::filesystem::remove(out, ec);
		error = "cannot read compiled SPIR-V";
		return std::nullopt;
	}
	const auto bytes = reader.tellg();
	if (bytes <= 0 || (bytes % 4) != 0)
	{
		std::filesystem::remove(out, ec);
		error = "compiled SPIR-V has invalid size";
		return std::nullopt;
	}
	std::vector<uint32_t> words(static_cast<std::size_t>(bytes) / 4u);
	reader.seekg(0, std::ios::beg);
	reader.read(reinterpret_cast<char *>(words.data()), bytes);
	reader.close();
	std::filesystem::remove(out, ec);
	return words;
}

std::optional<std::vector<uint32_t>> spirvFromGlsl(const std::string &glsl, bool pixel, std::string &error)
{
	return compileGlsl(glsl, pixel ? ".frag" : ".vert", error);
}

std::optional<std::vector<uint32_t>> spirvComputeFromGlsl(const std::string &glsl, std::string &error)
{
	return compileGlsl(glsl, ".comp", error);
}

}
