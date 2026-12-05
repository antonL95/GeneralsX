#include "Capture.h"
#include "FixedDescribe.h"
#include "FixedSynthetic.h"

#include "RetailShader/Bytecode.h"

#include <cinttypes>
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <vector>

namespace
{

void describe(const RetailShader::FixedDrawState &state, bool pixelFixed, const std::string &name)
{
	std::printf("vertex\t%s\t%s\n", ShaderTrial::describeFixedVertex(state, pixelFixed).c_str(), name.c_str());
	std::printf("pixel\t%s\t%s\n", pixelFixed ? ShaderTrial::describeFixedPixel(state).c_str() : "shader", name.c_str());
	std::printf("fog\t%s\t%s\t%s\n", ShaderTrial::describeFog(state).c_str(), pixelFixed ? "ffpixel" : "shaderpixel", name.c_str());
	std::printf("alphatest\t%s\t%s\n", ShaderTrial::describeAlphaTest(state).c_str(), name.c_str());
}

}

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: retail_shader_ffkeys <capture folder>\n");
		return 2;
	}
	std::vector<std::filesystem::path> captures;
	for (const auto &entry : std::filesystem::directory_iterator(argv[1]))
		if (entry.is_regular_file() && ShaderTrial::isFixedCapture(entry.path().string()))
			captures.push_back(entry.path());
	std::sort(captures.begin(), captures.end());
	unsigned failures = 0;
	for (const auto &path : captures)
	{
		std::string error;
		const auto capture = ShaderTrial::readFixedCapture(path.string(), error);
		const std::string name = path.filename().string();
		if (!capture)
		{
			std::printf("fail\t%s\t%s\n", name.c_str(), error.c_str());
			++failures;
			continue;
		}
		describe(capture->state, capture->ps.empty(), name);
		if (!capture->ps.empty())
			std::printf("pixelshader\t%016" PRIx64 "\t%s\n", RetailShader::bytecodeHash(capture->ps), name.c_str());
		if (const auto plain = ShaderTrial::withoutLeftoverTransforms(capture->state))
			describe(*plain, capture->ps.empty(), "synthetic:" + name + "-plain-texcoords");
	}
	for (const auto &draw : ShaderTrial::syntheticFixedDraws())
		describe(draw.state, true, draw.name);
	std::printf("captures\t%zu\tfailures=%u\n", captures.size(), failures);
	return failures ? 1 : 0;
}
