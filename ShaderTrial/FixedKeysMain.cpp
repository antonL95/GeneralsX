#include "Capture.h"
#include "FixedDescribe.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <vector>

int main(int argc, char **argv)
{
	if (argc < 2)
	{
		std::fprintf(stderr, "usage: retail_shader_ffkeys <capture folder>\n");
		return 2;
	}
	std::vector<std::filesystem::path> captures;
	for (const auto &entry : std::filesystem::directory_iterator(argv[1]))
		if (entry.path().filename().string().starts_with("capture.bin") && ShaderTrial::isFixedCapture(entry.path().string()))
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
		const bool pixelFixed = capture->ps.empty();
		std::printf("vertex\t%s\t%s\n", ShaderTrial::describeFixedVertex(capture->state, pixelFixed).c_str(), name.c_str());
		std::printf("pixel\t%s\t%s\n", pixelFixed ? ShaderTrial::describeFixedPixel(capture->state).c_str() : "shader", name.c_str());
		std::printf("fog\t%s\t%s\t%s\n", ShaderTrial::describeFog(capture->state).c_str(), pixelFixed ? "ffpixel" : "shaderpixel",
			name.c_str());
		std::printf("alphatest\t%s\t%s\n", ShaderTrial::describeAlphaTest(capture->state).c_str(), name.c_str());
	}
	std::printf("captures\t%zu\tfailures=%u\n", captures.size(), failures);
	return failures ? 1 : 0;
}
