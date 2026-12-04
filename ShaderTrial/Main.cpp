#include "Capture.h"
#include "Compare.h"
#include "FixedWays.h"
#include "GpuRun.h"
#include "Reference.h"
#include "Sm.h"
#include "CaptureLayout.h"
#include "Ways.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <string>

namespace
{

using namespace ShaderTrial;

ConstantBlock constantsFrom(const std::array<std::array<float, 4>, 256> &floats, const Capture &capture)
{
	ConstantBlock block{};
	for (unsigned i = 0; i < constantRegisters; ++i)
		std::copy(floats[i].begin(), floats[i].end(), block.c[i]);
	for (unsigned i = 0; i < 16; ++i)
		block.b[i / 4][i % 4] = capture.vsBooleans[i];
	block.alpha[0] = capture.alphaTest ? 1.0f : 0.0f;
	block.alpha[1] = float(capture.alphaRef) / 255.0f;
	return block;
}

void cropToMesh(const Capture &capture, const Shader &vs, ConstantBlock &vsConstants, uint32_t width, uint32_t height)
{
	float minX = std::numeric_limits<float>::infinity(), minY = minX, maxX = -minX, maxY = -minX;
	const SampleFunction none = [](uint32_t, float, float) -> Vec4 { return {}; };
	for (const auto &vertex : capture.vertices)
	{
		const auto output = execute(vs, vertexInput(vs, vertex), vsConstants, none);
		if (output.position[3] <= 0.0f)
			continue;
		const float x = output.position[0] / output.position[3], y = output.position[1] / output.position[3];
		minX = std::min(minX, x);
		maxX = std::max(maxX, x);
		minY = std::min(minY, y);
		maxY = std::max(maxY, y);
	}
	const float margin = 1.08f;
	const float scaleX = 2.0f / ((maxX - minX) * margin), scaleY = 2.0f / ((maxY - minY) * margin);
	vsConstants.viewport[0] = scaleX;
	vsConstants.viewport[1] = scaleY;
	vsConstants.viewport[2] = -(minX + maxX) * 0.5f * scaleX - 1.0f / float(width);
	vsConstants.viewport[3] = -(minY + maxY) * 0.5f * scaleY + 1.0f / float(height);
}

void writePicture(const std::string &path, const Frame &frame)
{
	std::ofstream file(path, std::ios::binary);
	file << "P6\n" << frame.width << " " << frame.height << "\n255\n";
	for (size_t i = 0; i < static_cast<size_t>(frame.width) * frame.height; ++i)
		for (unsigned c = 0; c < 3; ++c)
			file.put(static_cast<char>(std::clamp(frame.rgba[i * 4 + c], 0.0f, 1.0f) * 255.0f + 0.5f));
}

void writeRaw(const std::string &path, const Frame &frame)
{
	std::ofstream file(path, std::ios::binary);
	file.write(reinterpret_cast<const char *>(frame.rgba.data()), static_cast<std::streamsize>(frame.rgba.size() * sizeof(float)));
}

int runFixed(const std::string &path, const std::string &folder, const std::string &ways)
{
	std::string error;
	const auto capture = readFixedCapture(path, error);
	if (!capture)
	{
		std::fprintf(stderr, "capture: %s\n", error.c_str());
		return 1;
	}
	std::printf("fixed function capture %s\n", describeFixedCapture(*capture).c_str());
	const uint32_t width = 256, height = 256;
	std::map<std::string, Frame> frames;
	int failures = 0;
	for (const auto &way : fixedWayNames())
	{
		if (ways.find(way) == std::string::npos)
			continue;
		if (!fixedWayApplies(way, *capture))
		{
			std::printf("%s: not run, a pixel shader is bound\n", way.c_str());
			continue;
		}
		const auto begin = std::chrono::steady_clock::now();
		auto frame = runFixedWay(way, *capture, width, height, folder, error);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		if (!frame)
		{
			std::printf("%s: FAILED %s\n", way.c_str(), error.c_str());
			++failures;
			continue;
		}
		std::printf("%s: %.1f ms\n", way.c_str(), ms);
		writePicture(folder + "/" + way + ".ppm", *frame);
		writeRaw(folder + "/" + way + ".f32", *frame);
		frames.emplace(way, std::move(*frame));
	}
	const auto judged = [&](const std::string &a, const std::string &b) {
		const bool dxvk = frames.contains("ff-dxvk-vulkan") || frames.contains("ff-dxvk-metal");
		if (dxvk)
			return (a == "ff-dxvk-metal" && b == "ff-metal") || (a == "ff-dxvk-vulkan" && b == "ff-vulkan");
		return a == "ff-metal" && b == "ff-vulkan";
	};
	for (auto a = frames.begin(); a != frames.end(); ++a)
		for (auto b = std::next(a); b != frames.end(); ++b)
		{
			const std::vector<uint8_t> everyPixel(a->second.rgba.size() / 4, 1);
			const bool checked = judged(a->first, b->first);
			const double worst = printComparison(a->first + " vs " + b->first + (checked ? " (judged, every pixel)" : " (every pixel)"),
				a->second, b->second, everyPixel);
			if (checked && worst > 4.0 / 255.0)
			{
				std::printf("%s vs %s: differs by more than 4/255\n", a->first.c_str(), b->first.c_str());
				++failures;
			}
		}
	return failures ? 1 : 0;
}

}

int main(int argc, char **argv)
{
	if (argc < 3)
	{
		std::fprintf(stderr, "usage: %s <capture> <output folder> [ways]\n", argv[0]);
		return 2;
	}
	if (isFixedCapture(argv[1]))
		return runFixed(argv[1], argv[2], argc > 3 ? argv[3] : "ff-vulkan,ff-metal,ff-dxvk-vulkan,ff-dxvk-metal");
	std::string error;
	const auto capture = readCapture(argv[1], error);
	if (!capture)
	{
		std::fprintf(stderr, "capture: %s\n", error.c_str());
		return 1;
	}
	const auto vs = decode(capture->vs, error);
	const auto ps = vs ? decode(capture->ps, error) : std::nullopt;
	if (!vs || !ps)
	{
		std::fprintf(stderr, "decode: %s\n", error.c_str());
		return 1;
	}
	const std::string folder = argv[2];
	const std::string ways = argc > 3 ? argv[3] : "own-metal,own-vulkan,dxso-vulkan,dxso-metal";
	std::ofstream(folder + "/vs.asm") << disassemble(*vs);
	std::ofstream(folder + "/ps.asm") << disassemble(*ps);
	const uint32_t width = 256, height = 256;
	auto vsConstants = constantsFrom(capture->vsFloats, *capture);
	auto psConstants = constantsFrom(capture->psFloats, *capture);
	cropToMesh(*capture, *vs, vsConstants, width, height);
	std::printf("capture %s: %zu vertices, %zu triangles, %zu samplers, viewport %ux%u, alpha test %u ref %u\n",
		capture->label.c_str(), capture->vertices.size(), capture->indices.size() / 3, capture->samplers.size(),
		capture->viewportWidth, capture->viewportHeight, capture->alphaTest, capture->alphaRef);
	for (const auto &sampler : capture->samplers)
	{
		std::string states;
		for (const auto &[state, value] : sampler.states)
			states += " " + std::to_string(state) + "=" + std::to_string(value);
		std::printf("sampler s%u: %ux%u format 0x%x%s, states%s\n", sampler.slot, sampler.image.width, sampler.image.height,
			sampler.image.format, sampler.substituted ? " (not readable, white used)" : "", states.c_str());
	}

	const auto started = std::chrono::steady_clock::now();
	const Frame reference = renderReference(*capture, *vs, *ps, vsConstants, psConstants, width, height);
	std::printf("reference: %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
	writePicture(folder + "/reference.ppm", reference);
	writeRaw(folder + "/reference.f32", reference);

	const double tolerance = 4.0 / 255.0;
	std::map<std::string, Frame> frames;
	int failures = 0;
	for (const auto &way : wayNames())
	{
		if (ways.find(way) == std::string::npos)
			continue;
		const auto begin = std::chrono::steady_clock::now();
		auto frame = runWay(way, *capture, *vs, *ps, vsConstants, psConstants, width, height, folder, error);
		const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin).count();
		if (!frame)
		{
			std::printf("%s: FAILED %s\n", way.c_str(), error.c_str());
			++failures;
			continue;
		}
		std::printf("%s: %.1f ms\n", way.c_str(), ms);
		writePicture(folder + "/" + way + ".ppm", *frame);
		writeRaw(folder + "/" + way + ".f32", *frame);
		if (printComparison(way + " vs reference", reference, *frame, reference.reliable) > tolerance)
		{
			std::printf("%s: differs from the reference by more than %.0f/255\n", way.c_str(), tolerance * 255.0);
			++failures;
		}
		frames.emplace(way, std::move(*frame));
	}
	const std::vector<uint8_t> everyPixel(reference.reliable.size(), 1);
	for (auto a = frames.begin(); a != frames.end(); ++a)
		for (auto b = std::next(a); b != frames.end(); ++b)
			printComparison(a->first + " vs " + b->first + " (every pixel)", a->second, b->second, everyPixel);
	return failures ? 1 : 0;
}
