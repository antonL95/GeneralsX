#include "FixedWays.h"

#include "FixedDxvkBridge.h"
#include "GpuRun.h"
#include "SpirvPatch.h"

#include "RetailShader/Msl.h"
#include "RetailShader/Spirv.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>

namespace ShaderTrial
{
namespace
{

using namespace RetailShader;

void save(const std::string &path, const std::string &text)
{
	std::ofstream(path) << text;
}

AttributeFormat attributeFormat(uint32_t type)
{
	switch (type)
	{
		case DeclType::Float1: return AttributeFormat::Float1;
		case DeclType::Float2: return AttributeFormat::Float2;
		case DeclType::Float3: return AttributeFormat::Float3;
		case DeclType::Float4: return AttributeFormat::Float4;
		default: return AttributeFormat::Color;
	}
}

std::array<float, 4> clipPosition(const FixedCapture &capture, uint32_t vertex)
{
	const auto &state = capture.state;
	const uint8_t *base = capture.vertices.data() + static_cast<size_t>(vertex) * capture.stride;
	float position[4] = {0.0f, 0.0f, 0.0f, 1.0f};
	const bool screen = state.elements.front().type == DeclType::Float4;
	std::memcpy(position, base + state.elements.front().offset, screen ? 16 : 12);
	if (screen)
	{
		const float w = position[3] == 0.0f ? 1.0f : 1.0f / position[3];
		const float x = (position[0] - state.viewport[0]) * 2.0f / state.viewport[2] - 1.0f;
		const float y = 1.0f - (position[1] - state.viewport[1]) * 2.0f / state.viewport[3];
		return {x * w, y * w, position[2] * w, w};
	}
	const auto apply = [](const float (&in)[4], const float (&m)[4][4], float (&out)[4]) {
		for (unsigned column = 0; column < 4; ++column)
			out[column] = in[0] * m[0][column] + in[1] * m[1][column] + in[2] * m[2][column] + in[3] * m[3][column];
	};
	float world[4], view[4], clip[4];
	apply(position, state.world, world);
	apply(world, state.view, view);
	apply(view, state.projection, clip);
	return {clip[0], clip[1], clip[2], clip[3]};
}

std::array<float, 4> cropFor(const FixedCapture &capture, uint32_t width, uint32_t height)
{
	float minX = std::numeric_limits<float>::infinity(), minY = minX, maxX = -minX, maxY = -minX;
	for (const auto index : capture.indices)
	{
		const auto clip = clipPosition(capture, index);
		if (clip[3] <= 0.0f)
			continue;
		minX = std::min(minX, clip[0] / clip[3]);
		maxX = std::max(maxX, clip[0] / clip[3]);
		minY = std::min(minY, clip[1] / clip[3]);
		maxY = std::max(maxY, clip[1] / clip[3]);
	}
	if (!(maxX > minX) || !(maxY > minY))
		return {1.0f, 1.0f, -1.0f / float(width), 1.0f / float(height)};
	const float margin = 1.08f;
	const float scaleX = 2.0f / ((maxX - minX) * margin), scaleY = 2.0f / ((maxY - minY) * margin);
	return {scaleX, scaleY, -(minX + maxX) * 0.5f * scaleX - 1.0f / float(width),
		-(minY + maxY) * 0.5f * scaleY + 1.0f / float(height)};
}

bool finish(Translation &translation, bool metal, std::string &error)
{
	if (translation.spirv.empty())
	{
		auto spirv = spirvFromGlsl(translation.text, translation.shaderInterface.pixel, error);
		if (!spirv)
			return false;
		translation.spirv = std::move(*spirv);
	}
	if (!metal)
		return true;
	const auto msl = mslFromSpirv(translation.spirv, mslContract(translation.shaderInterface), error);
	if (!msl)
		return false;
	translation.text = msl->text;
	translation.entry = msl->entry;
	return true;
}

std::optional<GpuProgram> fixedProgram(const FixedCapture &capture, bool metal, const Options &options, uint32_t width,
	uint32_t height, const std::string &folder, std::string &error)
{
	const bool pixelFixed = capture.ps.empty();
	const auto vertexKey = fixedVertexKey(capture.state, pixelFixed, error);
	if (!vertexKey)
		return std::nullopt;
	auto vertex = fixedVertexShader(*vertexKey, error, options);
	if (!vertex)
		return std::nullopt;
	std::optional<Translation> pixel;
	if (pixelFixed)
	{
		const auto pixelKey = fixedPixelKey(capture.state, error);
		if (!pixelKey)
			return std::nullopt;
		pixel = fixedPixelShader(*pixelKey, error, options);
	}
	else
		pixel = translate(capture.ps, options, error);
	if (!pixel)
		return std::nullopt;
	const bool own = options.spirvWriter == SpirvWriter::Own;
	const std::string prefix = folder + (own ? (metal ? "/ff-writer-metal" : "/ff-writer-vulkan") : (metal ? "/ff-metal" : "/ff-vulkan"));
	save(prefix + "-vs.glsl", vertex->text);
	save(prefix + "-ps.glsl", pixel->text);
	if (!finish(*vertex, metal, error) || !finish(*pixel, metal, error))
		return std::nullopt;
	if (metal)
	{
		save(prefix + "-vs.metal", vertex->text);
		save(prefix + "-ps.metal", pixel->text);
	}
	Constants vertexConstants{};
	fixedVertexConstants(capture.state, vertexConstants);
	Constants pixelConstants{};
	if (!pixelFixed)
		for (unsigned i = 0; i < capture.psConstants.size(); ++i)
			std::copy(capture.psConstants[i].begin(), capture.psConstants[i].end(), pixelConstants.c[i]);
	Constants fixedPixel{};
	fixedPixelConstants(capture.state, fixedPixel);
	if (pixelFixed)
		pixelConstants = fixedPixel;
	else
		pixelConstants.fixed = fixedPixel.fixed;
	GpuProgram program;
	for (const auto &input : vertex->shaderInterface.inputs)
		for (const auto &element : capture.state.elements)
			if (element.usage == input.usage && element.index == input.usageIndex)
				program.attributes.push_back({input.location, 0, attributeFormat(element.type), element.offset});
	program.stream = VertexStream{capture.vertices, capture.stride};
	program.crop = cropFor(capture, width, height);
	program.buffers.push_back({true, false, glslVertexConstantBinding, mslVertexConstantBuffer, 0,
		vertexConstants.pack(uniformLayout(vertex->shaderInterface))});
	program.buffers.push_back({false, true, glslPixelConstantBinding, 0, mslPixelConstantBuffer,
		pixelConstants.pack(uniformLayout(pixel->shaderInterface))});
	program.samplerSpirvBase = glslPixelTextureBinding;
	program.vertexEntry = vertex->entry;
	program.pixelEntry = pixel->entry;
	if (metal)
	{
		program.vertexMsl = vertex->text;
		program.pixelMsl = pixel->text;
	}
	else
	{
		program.vertexSpirv = vertex->spirv;
		program.pixelSpirv = pixel->spirv;
	}
	return program;
}

constexpr unsigned dxvkMetalVertexBuffers[] = {1, 2};
constexpr unsigned dxvkMetalPixelBuffers[] = {0, 1, 2};
constexpr unsigned dxvkMetalPushVertex = 4;
constexpr unsigned dxvkMetalPushPixel = 3;

std::optional<GpuProgram> dxvkProgram(const FixedCapture &capture, bool metal, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error)
{
	auto dxvk = fixedDxvkProgram(capture.state, error);
	if (!dxvk)
		return std::nullopt;
	for (uint32_t location = 0; location < 32; ++location)
		if ((dxvk->pixelInputMask >> location & 1u) && !(dxvk->vertexOutputMask >> location & 1u))
			if (!zeroUnwrittenInput(dxvk->pixelSpirv, location, error))
				return std::nullopt;
	GpuProgram program;
	const uint32_t zeroOffset = capture.stride;
	const uint32_t stride = capture.stride + 16;
	for (const auto &input : dxvk->inputs)
	{
		const auto element = std::find_if(capture.state.elements.begin(), capture.state.elements.end(), [&](const auto &item) {
			return item.usage == input.usage && item.index == input.index;
		});
		if (element == capture.state.elements.end())
			program.attributes.push_back({input.location, 0, AttributeFormat::Float4, zeroOffset});
		else
			program.attributes.push_back({input.location, 0, attributeFormat(element->type), element->offset});
	}
	const size_t vertexCount = capture.vertices.size() / capture.stride;
	std::vector<uint8_t> widened(vertexCount * stride, 0);
	for (size_t i = 0; i < vertexCount; ++i)
		std::memcpy(widened.data() + i * stride, capture.vertices.data() + i * capture.stride, capture.stride);
	program.stream = VertexStream{std::move(widened), stride};
	program.crop = cropFor(capture, width, height);
	unsigned vertexBuffers = 0, pixelBuffers = 0;
	for (auto &buffer : dxvk->buffers)
		program.buffers.push_back({buffer.vertex, buffer.pixel, buffer.binding,
			buffer.vertex ? dxvkMetalVertexBuffers[vertexBuffers++] : 0, buffer.pixel ? dxvkMetalPixelBuffers[pixelBuffers++] : 0,
			std::move(buffer.bytes)});
	program.push = std::move(dxvk->push);
	program.pushMetalVertexIndex = dxvkMetalPushVertex;
	program.pushMetalPixelIndex = dxvkMetalPushPixel;
	if (!metal)
	{
		program.vertexEntry = program.pixelEntry = "main";
		program.vertexSpirv = std::move(dxvk->vertexSpirv);
		program.pixelSpirv = std::move(dxvk->pixelSpirv);
		for (const auto &sampler : capture.samplers)
			program.textureBindings.emplace_back(sampler.slot, fixedDxvkImageSlot(sampler.slot));
		return program;
	}
	MslOptions vertexOptions, pixelOptions;
	pixelOptions.pixel = true;
	for (const auto &buffer : program.buffers)
	{
		if (buffer.vertex)
			vertexOptions.resources.push_back({0, buffer.binding, buffer.metalVertexIndex, false});
		if (buffer.pixel)
			pixelOptions.resources.push_back({0, buffer.binding, buffer.metalPixelIndex, false});
	}
	vertexOptions.resources.push_back({0, 0, program.pushMetalVertexIndex, true});
	pixelOptions.resources.push_back({0, 0, program.pushMetalPixelIndex, true});
	for (uint32_t slot = 0; slot < fixedStageCount; ++slot)
		pixelOptions.resources.push_back({0, fixedDxvkImageSlot(slot), slot, false});
	const auto vertexMsl = mslFromSpirv(dxvk->vertexSpirv, vertexOptions, error);
	if (!vertexMsl)
		return std::nullopt;
	const auto pixelMsl = mslFromSpirv(dxvk->pixelSpirv, pixelOptions, error);
	if (!pixelMsl)
		return std::nullopt;
	save(folder + "/ff-dxvk-vs.metal", vertexMsl->text);
	save(folder + "/ff-dxvk-ps.metal", pixelMsl->text);
	program.vertexEntry = vertexMsl->entry;
	program.pixelEntry = pixelMsl->entry;
	program.vertexMsl = vertexMsl->text;
	program.pixelMsl = pixelMsl->text;
	return program;
}

}

std::vector<std::string> fixedWayNames()
{
#ifdef __APPLE__
	return {"ff-vulkan", "ff-metal", "ff-writer-vulkan", "ff-writer-metal", "ff-dxvk-vulkan", "ff-dxvk-metal"};
#else
	return {"ff-vulkan", "ff-writer-vulkan", "ff-dxvk-vulkan"};
#endif
}

bool fixedWayApplies(const std::string &way, const FixedCapture &capture)
{
	return way.starts_with("ff-dxvk") ? capture.ps.empty() : true;
}

std::optional<Frame> runFixedWay(const std::string &way, const FixedCapture &capture, uint32_t width, uint32_t height,
	const std::string &folder, std::string &error)
{
	const bool metal = way.ends_with("metal");
	Options options;
	options.spirvWriter = SpirvWriter::Glslang;
	if (way.starts_with("ff-writer"))
		options.spirvWriter = SpirvWriter::Own;
	const auto program = way.starts_with("ff-dxvk") ? dxvkProgram(capture, metal, width, height, folder, error) :
		fixedProgram(capture, metal, options, width, height, folder, error);
	if (!program)
		return std::nullopt;
	Capture adapter;
	adapter.indices = capture.indices;
	adapter.samplers = capture.samplers;
	adapter.label = capture.label;
	adapter.viewportWidth = static_cast<uint32_t>(capture.state.viewport[2]);
	adapter.viewportHeight = static_cast<uint32_t>(capture.state.viewport[3]);
	const ConstantBlock unused{};
	return metal ? renderMetal(adapter, *program, unused, unused, width, height, error)
		: renderVulkan(adapter, *program, unused, unused, width, height, error);
}

std::string describeFixedCapture(const FixedCapture &capture)
{
	std::string error;
	const bool pixelFixed = capture.ps.empty();
	const auto vertexKey = fixedVertexKey(capture.state, pixelFixed, error);
	const auto pixelKey = pixelFixed ? fixedPixelKey(capture.state, error) : std::nullopt;
	std::string text = capture.label + ": fvf 0x" + [&] {
		char buffer[16];
		std::snprintf(buffer, sizeof(buffer), "%x", capture.fvf);
		return std::string(buffer);
	}() + ", " + std::to_string(capture.vertices.size() / capture.stride) + " vertices, " +
		std::to_string(capture.indices.size() / 3) + " triangles, " + std::to_string(capture.state.lights.size()) + " lights, " +
		std::to_string(activeFixedStages(capture.state)) + " stages, pixel " +
		(pixelFixed ? "fixed" : "shader (" + std::to_string(capture.ps.size()) + " tokens)");
	if (vertexKey)
		text += ", vertex key " + std::to_string(fixedKeyHash(*vertexKey));
	if (pixelKey)
		text += ", pixel key " + std::to_string(fixedKeyHash(*pixelKey));
	if (!error.empty())
		text += ", " + error;
	for (const auto &sampler : capture.samplers)
		if (!sampler.substituted)
			text += "\n  stage " + std::to_string(sampler.slot) + ": " + std::to_string(sampler.image.width) + "x" +
				std::to_string(sampler.image.height);
	return text;
}

}
