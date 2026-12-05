#include "Capture.h"
#include "Compare.h"
#include "FixedWays.h"
#include "GpuRun.h"
#include "Reference.h"
#include "Sm.h"
#include "CaptureLayout.h"
#include "Ways.h"

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <map>
#include <string>
#include <vector>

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

struct VisibleTriangles
{
	float medianEdge = 0.0f;
	float centreX = 0.0f;
	float centreY = 0.0f;
};

VisibleTriangles visibleTriangles(const Capture &capture, const std::vector<std::array<float, 3>> &screen)
{
	std::vector<float> edges;
	std::vector<std::array<float, 2>> centres;
	for (size_t i = 0; i + 2 < capture.indices.size(); i += 3)
	{
		const auto &a = screen[capture.indices[i]], &b = screen[capture.indices[i + 1]], &c = screen[capture.indices[i + 2]];
		if (a[2] <= 0.0f || b[2] <= 0.0f || c[2] <= 0.0f)
			continue;
		const float cx = (a[0] + b[0] + c[0]) / 3.0f, cy = (a[1] + b[1] + c[1]) / 3.0f;
		if (std::fabs(cx) > 1.0f || std::fabs(cy) > 1.0f)
			continue;
		edges.push_back(std::min({std::hypot(a[0] - b[0], a[1] - b[1]), std::hypot(b[0] - c[0], b[1] - c[1]),
			std::hypot(c[0] - a[0], c[1] - a[1])}));
		centres.push_back({cx, cy});
	}
	VisibleTriangles result;
	if (edges.empty())
		return result;
	const auto middle = [](std::vector<float> values) {
		std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(values.size() / 2), values.end());
		return values[values.size() / 2];
	};
	result.medianEdge = middle(edges);
	std::vector<float> xs, ys;
	for (const auto &[x, y] : centres)
	{
		xs.push_back(x);
		ys.push_back(y);
	}
	const float mx = middle(xs), my = middle(ys);
	const auto nearest = std::min_element(centres.begin(), centres.end(), [&](const auto &l, const auto &r) {
		return std::hypot(l[0] - mx, l[1] - my) < std::hypot(r[0] - mx, r[1] - my);
	});
	result.centreX = (*nearest)[0];
	result.centreY = (*nearest)[1];
	return result;
}

void cropToMesh(const Capture &capture, const Shader &vs, ConstantBlock &vsConstants, uint32_t width, uint32_t height)
{
	float minX = std::numeric_limits<float>::infinity(), minY = minX, maxX = -minX, maxY = -minX;
	float nearDepth = minX, farDepth = -minX;
	const SampleFunction none = [](uint32_t, float, float, float) -> Vec4 { return {}; };
	std::vector<std::array<float, 3>> screen;
	screen.reserve(capture.vertices.size());
	for (const auto &vertex : capture.vertices)
	{
		const auto output = execute(vs, vertexInput(vs, vertex), vsConstants, none);
		if (output.position[3] <= 0.0f)
		{
			screen.push_back({0.0f, 0.0f, 0.0f});
			continue;
		}
		const float x = output.position[0] / output.position[3], y = output.position[1] / output.position[3];
		screen.push_back({x, y, 1.0f});
		nearDepth = std::min(nearDepth, output.position[2] / output.position[3]);
		farDepth = std::max(farDepth, output.position[2] / output.position[3]);
		minX = std::min(minX, x);
		maxX = std::max(maxX, x);
		minY = std::min(minY, y);
		maxY = std::max(maxY, y);
	}
	const float meshBounds[4]{minX, minY, maxX, maxY};
	minX = std::max(minX, -1.0f);
	minY = std::max(minY, -1.0f);
	maxX = std::min(maxX, 1.0f);
	maxY = std::min(maxY, 1.0f);
	if (!(minX < maxX && minY < maxY))
	{
		std::printf("crop: the mesh lies outside the captured view, x %g to %g, y %g to %g, %zu of %zu vertices behind the eye\n",
			meshBounds[0], meshBounds[2], meshBounds[1], meshBounds[3],
			static_cast<size_t>(std::count_if(screen.begin(), screen.end(), [](const auto &p) { return p[2] <= 0.0f; })),
			screen.size());
		return;
	}
	const float margin = 1.08f;
	float halfX = (maxX - minX) * 0.5f * margin, halfY = (maxY - minY) * 0.5f * margin;
	const auto visible = visibleTriangles(capture, screen);
	if (visible.medianEdge == 0.0f)
		std::printf("crop: no triangle of the mesh is in view, %zu of %zu vertices behind the eye, depth %g to %g\n",
			static_cast<size_t>(std::count_if(screen.begin(), screen.end(), [](const auto &p) { return p[2] <= 0.0f; })),
			screen.size(), nearDepth, farDepth);
	const float edgePixels = visible.medianEdge / std::max(halfX, halfY) * 0.5f * float(std::min(width, height));
	const float zoom = edgePixels > 0.0f ? std::clamp(6.0f / edgePixels, 1.0f, 16.0f) : 1.0f;
	float centreX = (minX + maxX) * 0.5f, centreY = (minY + maxY) * 0.5f;
	if (zoom > 1.0f)
	{
		halfX /= zoom;
		halfY /= zoom;
		centreX = std::clamp(visible.centreX, minX + halfX, maxX - halfX);
		centreY = std::clamp(visible.centreY, minY + halfY, maxY - halfY);
		std::printf("crop: zoomed %.1fx around a visible triangle near the middle of the mesh, median edge %.1f trial pixels\n",
			zoom, edgePixels * zoom);
	}
	const float scaleX = 1.0f / halfX, scaleY = 1.0f / halfY;
	vsConstants.viewport[0] = scaleX;
	vsConstants.viewport[1] = scaleY;
	vsConstants.viewport[2] = -centreX * scaleX - 1.0f / float(width);
	vsConstants.viewport[3] = -centreY * scaleY + 1.0f / float(height);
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

int sameBitsAsGlslang(const std::map<std::string, Frame> &frames, const std::string &writer, const std::string &glslang)
{
	const auto own = frames.find(writer), reference = frames.find(glslang);
	if (own == frames.end() || reference == frames.end())
		return 0;
	size_t differing = 0, first = 0;
	for (size_t i = 0; i < own->second.rgba.size(); ++i)
		if (std::bit_cast<uint32_t>(own->second.rgba[i]) != std::bit_cast<uint32_t>(reference->second.rgba[i]) &&
			!(std::isnan(own->second.rgba[i]) && std::isnan(reference->second.rgba[i])) && differing++ == 0)
			first = i;
	if (!differing)
	{
		std::printf("%s vs %s: same bits in every pixel\n", writer.c_str(), glslang.c_str());
		return 0;
	}
	std::printf("%s vs %s: %zu values differ in bits, first at pixel %zu component %zu (%.9g vs %.9g)\n", writer.c_str(),
		glslang.c_str(), differing, first / 4, first % 4, own->second.rgba[first], reference->second.rgba[first]);
	return 1;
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
	failures += sameBitsAsGlslang(frames, "ff-writer-vulkan", "ff-vulkan") + sameBitsAsGlslang(frames, "ff-writer-metal", "ff-metal");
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
		return runFixed(argv[1], argv[2],
			argc > 3 ? argv[3] : "ff-vulkan,ff-metal,ff-writer-vulkan,ff-writer-metal,ff-dxvk-vulkan,ff-dxvk-metal");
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
	const std::string ways = argc > 3 ? argv[3] : "own-metal,own-vulkan,writer-metal,writer-vulkan,dxso-vulkan,dxso-metal";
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
		std::printf("sampler s%u: %ux%u%s format 0x%x%s, states%s\n", sampler.slot, sampler.image.width, sampler.image.height,
			sampler.image.volume ? ("x" + std::to_string(sampler.image.depth)).c_str() : "", sampler.image.format, sampler.substituted ? " (not readable, white used)" : "", states.c_str());
	}

	const auto started = std::chrono::steady_clock::now();
	const Frame reference = renderReference(*capture, *vs, *ps, vsConstants, psConstants, width, height);
	std::printf("reference: %.1f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count());
	writePicture(folder + "/reference.ppm", reference);
	writeRaw(folder + "/reference.f32", reference);

	const double tolerance = 4.0 / 255.0;
	constexpr size_t dxsoAloneAllowance = 15;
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
	failures += sameBitsAsGlslang(frames, "writer-vulkan", "own-vulkan") + sameBitsAsGlslang(frames, "writer-metal", "own-metal");
	std::printf("reference: the stability rule alone excludes %u pixels; route pairs skip %u tie pixels (%u depth, %u alpha, %u edge)\n",
		reference.unstable, reference.depthTies + reference.alphaTies + reference.edgeTies, reference.depthTies,
		reference.alphaTies, reference.edgeTies);
	const auto backend = [](const std::string &way) { return way.substr(way.rfind('-') + 1); };
	for (auto a = frames.begin(); a != frames.end(); ++a)
		for (auto b = std::next(a); b != frames.end(); ++b)
		{
			const bool judged = backend(a->first) == backend(b->first);
			std::vector<uint8_t> mask = reference.routes;
			size_t besideReference = 0, dxsoAlone = 0;
			const bool firstOwn = a->first.rfind("own-", 0) == 0 || a->first.rfind("writer-", 0) == 0;
			const bool secondOwn = b->first.rfind("own-", 0) == 0 || b->first.rfind("writer-", 0) == 0;
			if (judged)
				for (size_t i = 0; i < mask.size(); ++i)
				{
					if (mask[i] != 1 || !reference.reliable[i])
						continue;
					float pair = 0.0f, first = 0.0f, second = 0.0f;
					for (unsigned c = 0; c < 4; ++c)
					{
						const float r = reference.rgba[i * 4 + c];
						const float x = a->second.rgba[i * 4 + c];
						const float y = b->second.rgba[i * 4 + c];
						pair = std::max(pair, std::fabs(x - y));
						first = std::max(first, std::fabs(x - r));
						second = std::max(second, std::fabs(y - r));
					}
					if (pair > tolerance && first <= tolerance && second <= tolerance)
					{
						mask[i] = 3;
						++besideReference;
					}
					else if (pair > tolerance && reference.reliable[i] == 2 && firstOwn != secondOwn &&
						(firstOwn ? first : second) <= tolerance)
					{
						mask[i] = 3;
						++dxsoAlone;
					}
				}
			const double difference = printComparison(a->first + " vs " + b->first +
				(judged ? " (judged, all but ties)" : " (all but ties)"), a->second, b->second, mask);
			if (judged)
				std::printf("%s vs %s: %zu unjudged pixels where only the dxso route leaves the reference by more than %.0f/255 "
					"(at most %zu allowed)\n", a->first.c_str(), b->first.c_str(), dxsoAlone, tolerance * 255.0, dxsoAloneAllowance);
			if (dxsoAlone > dxsoAloneAllowance)
			{
				std::printf("%s vs %s: too many pixels where only the dxso route leaves the reference\n", a->first.c_str(),
					b->first.c_str());
				++failures;
			}
			if (besideReference)
				std::printf("%s vs %s: %zu pixels differ by more than %.0f/255 but both stay within it of the reference\n",
					a->first.c_str(), b->first.c_str(), besideReference, tolerance * 255.0);
			if (judged && difference > tolerance)
			{
				std::printf("%s vs %s: differs by more than %.0f/255\n", a->first.c_str(), b->first.c_str(), tolerance * 255.0);
				++failures;
			}
		}
	return failures ? 1 : 0;
}
