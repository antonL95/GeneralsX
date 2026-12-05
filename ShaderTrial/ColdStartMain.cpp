#include "DeviceCheck.h"

#include "RenderPipelineList.h"
#include "RetailShader/Cache.h"

#include <sys/resource.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace
{

double processCpu()
{
	rusage usage{};
	getrusage(RUSAGE_SELF, &usage);
	const auto seconds = [](const timeval &value) {
		return static_cast<double>(value.tv_sec) + static_cast<double>(value.tv_usec) * 1e-6;
	};
	return seconds(usage.ru_utime) + seconds(usage.ru_stime);
}

double now()
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void printTimes(const char *phase, const ShaderTrial::DeviceTimes &times)
{
	std::printf("\t%s-shaders=%u\t%s-shader-ms=%.3f\t%s-shader-cpu-ms=%.3f\t%s-pipelines=%u\t%s-pipeline-ms=%.3f\t"
				"%s-pipeline-cpu-ms=%.3f\t%s-longest-ms=%.3f",
		phase, times.shaders, phase, times.shaderWall * 1e3, phase, times.shaderCpu * 1e3, phase, times.pipelines, phase,
		times.pipelineWall * 1e3, phase, times.pipelineCpu * 1e3, phase, times.longest * 1e3);
}

}

int main(int argc, char **argv)
{
	if (argc < 4)
	{
		std::fprintf(stderr, "usage: retail_shader_coldstart <dump folder> <pipeline list> cold|warm|record\n");
		return 2;
	}
	const double start = now();
	const std::filesystem::path dump = argv[1];
	const std::filesystem::path listPath = argv[2];
	const std::string_view mode = argv[3];
	if (mode != "cold" && mode != "warm" && mode != "record")
	{
		std::fprintf(stderr, "mode %s is not cold, warm or record\n", argv[3]);
		return 2;
	}
	ShaderTrial::DeviceCheck check;
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	check.setOptions(options);
	std::string error;
	if (!check.open(error))
	{
		std::fprintf(stderr, "no render device: %s\n", error.c_str());
		return 2;
	}
	std::vector<std::filesystem::path> files;
	for (const auto &entry : std::filesystem::directory_iterator(dump))
		files.push_back(entry.path());
	std::sort(files.begin(), files.end());
	check.takeTimes();

	std::size_t listed = 0;
	Render::RecipeWarmResult warmed;
	std::string listError;
	const double warmStart = now();
	if (mode == "warm")
	{
		const auto recipes = Render::Load_Pipeline_List(listPath, RetailShader::translatorVersion, listError);
		if (recipes)
		{
			listed = recipes->size();
			check.indexPrograms(files);
			warmed = check.warmPipelines(*recipes);
		}
	}
	const double warmWall = now() - warmStart;
	const auto warmTimes = check.takeTimes();

	const double drawStart = now();
	for (const auto &file : files)
		if (file.extension() == ".fxo")
			check.effect(file);
	const double drawWall = now() - drawStart;
	const auto firstUse = check.takeTimes();

	bool saved = false;
	if (mode == "record")
		saved = Render::Save_Pipeline_List(listPath, check.pipelines().Recipes(), RetailShader::translatorVersion, listError);

	std::printf("coldstart\tmode=%.*s\tlisted=%zu\twarm-created=%zu\twarm-present=%zu\twarm-unresolved=%zu\twarm-failed=%zu\t"
				"warm-ms=%.3f",
		static_cast<int>(mode.size()), mode.data(), listed, warmed.created, warmed.present, warmed.unresolved, warmed.failed,
		warmWall * 1e3);
	printTimes("warm", warmTimes);
	std::printf("\tfirst-use-ms=%.3f", drawWall * 1e3);
	printTimes("first", firstUse);
	const auto &stats = check.pipelines().Stats();
	std::printf("\trecipes=%zu\tunrecorded=%zu\tsaved=%s\tfailures=%u\tprocess-cpu-ms=%.3f\ttotal-ms=%.3f\tlist-error=%s\n",
		check.pipelines().Recipes().size(), stats.unrecorded, saved ? "yes" : "no", check.counts().failures,
		processCpu() * 1e3, (now() - start) * 1e3, listError.empty() ? "none" : listError.c_str());
	return check.counts().failures ? 1 : 0;
}
