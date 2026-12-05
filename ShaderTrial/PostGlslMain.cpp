#include "PostTokens.h"

#include "RetailShader/HandWritten.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <utility>

int main(int argc, char **argv)
{
	if (argc != 2)
	{
		std::fprintf(stderr, "usage: retail_shader_postglsl <output folder>\n");
		return 2;
	}
	const std::filesystem::path folder = argv[1];
	std::filesystem::create_directories(folder);
	const auto write = [&](const std::string &name, const std::string &text) {
		std::ofstream(folder / name) << text;
	};
	write("PostQuad.vert", RetailShader::postQuadVertex().text);
	const std::pair<const char *, std::span<const std::uint32_t>> passes[] = {{"BloomExtract", ShaderTrial::bloomExtractTokens},
		{"BloomBlur4Tap", ShaderTrial::bloomBlur4TapTokens}, {"BloomCompositeHDR", ShaderTrial::bloomCompositeHdrTokens},
		{"Copy", ShaderTrial::postCopyTokens}, {"BloomComposite", ShaderTrial::bloomCompositeTokens},
		{"ToneMapOnly", ShaderTrial::toneMapOnlyTokens}, {"FXAA", ShaderTrial::postFxaaTokens},
		{"GlowBlur4Tap", ShaderTrial::glowBlur4TapTokens}, {"ColorLookupAtlas", ShaderTrial::colorLookupAtlasTokens}};
	unsigned failures = 0;
	for (const auto &[name, tokens] : passes)
	{
		std::string error;
		const auto pixel = RetailShader::handWrittenShader(tokens, error);
		if (!pixel)
		{
			std::fprintf(stderr, "fail\t%s\t%s\n", name, error.c_str());
			++failures;
			continue;
		}
		write(std::string(name) + ".frag", pixel->text);
	}
	std::printf("post glsl\tfiles=%zu\tfailures=%u\n", std::size(passes) + 1 - failures, failures);
	return failures ? 1 : 0;
}
