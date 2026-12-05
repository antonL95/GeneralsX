#include "RetailShader/HandWritten.h"
#include "RetailShader/Spirv.h"

#include <glslang/Public/ShaderLang.h>

#include <cstdio>
#include <string>

int main()
{
	const auto linked = glslang::GetVersion();
	const std::string version = std::to_string(linked.major) + "." + std::to_string(linked.minor) + "." +
		std::to_string(linked.patch) + linked.flavor;
	const auto shaders = RetailShader::handWrittenShaders();
	std::string out = "#pragma once\n\n#include <cstddef>\n#include <cstdint>\n#include <span>\n\n"
		"namespace RetailShader::HandWrittenSpirv\n{\n\nstruct Entry\n{\n\tconst char *name;\n\tuint64_t glslHash;\n"
		"\tsize_t glslLength;\n\tstd::span<const uint32_t> words;\n};\n\n"
		"constexpr const char *glslangVersion = \"" + version + "\";\n";
	for (const auto &shader : shaders)
	{
		std::string error;
		const auto words = RetailShader::spirvFromGlsl(shader.translation.text, shader.translation.shaderInterface.pixel, error);
		if (!words)
		{
			std::fprintf(stderr, "%s: %s\n", shader.name.c_str(), error.c_str());
			return 1;
		}
		out += "\nconstexpr uint32_t " + shader.name + "[] = {";
		for (size_t i = 0; i < words->size(); ++i)
		{
			char word[16];
			std::snprintf(word, sizeof(word), "0x%08xu", (*words)[i]);
			out += (i % 8 == 0 ? "\n\t" : " ") + std::string(word) + (i + 1 < words->size() ? "," : "");
		}
		out += "\n};\n";
	}
	out += "\nconstexpr Entry shaders[] = {\n";
	for (const auto &shader : shaders)
	{
		char hash[32];
		std::snprintf(hash, sizeof(hash), "0x%016llxull", static_cast<unsigned long long>(RetailShader::glslTextHash(shader.translation.text)));
		out += "\t{\"" + shader.name + "\", " + hash + ", " + std::to_string(shader.translation.text.size()) + ", " + shader.name +
			"},\n";
	}
	out += "};\n\n}\n";
	std::fputs(out.c_str(), stdout);
	return 0;
}
