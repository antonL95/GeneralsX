#include "DeviceCheck.h"

#include "Capture.h"
#include "BuilderSample.h"
#include "FixedSynthetic.h"
#include "PostTokens.h"
#include "RetailPass.h"
#include "RetailShader/Bytecode.h"
#include "RetailShader/Cache.h"
#include "RetailShader/FixedDraw.h"
#include "RetailShader/FixedFunction.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Spirv.h"
#include "retailfx.h"
#include "retailfxstate.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <memory>
#include <span>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#if defined(GENERALSX_RENDER_VULKAN)
#include <SDL3/SDL_process.h>
#else
#include <spirv-tools/libspirv.hpp>
#endif

#if !defined(DEVICE_CHECK_BACKEND)
#define DEVICE_CHECK_BACKEND Metal
#endif

namespace ShaderTrial
{
namespace
{

std::uint64_t spirvHash(const std::vector<std::uint32_t> &words)
{
	std::uint64_t hash = 0xcbf29ce484222325ull;
	for (const auto word : words)
		hash = (hash ^ word) * 0x100000001b3ull;
	return hash;
}

std::string firstLine(const std::string &text)
{
	return text.substr(0, std::min(text.find('\n'), std::size_t(240)));
}

#if defined(GENERALSX_RENDER_VULKAN)
bool validateSpirv(const char *environment, const std::vector<std::uint32_t> &words, std::string &message)
{
	const char *args[] = {"spirv-val", "--target-env", environment, "-", nullptr};
	const auto properties = SDL_CreateProperties();
	if (!properties)
	{
		message = SDL_GetError();
		return false;
	}
	SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDIN_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
	SDL_SetBooleanProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
	const std::unique_ptr<SDL_Process, decltype(&SDL_DestroyProcess)> process(
		SDL_CreateProcessWithProperties(properties), SDL_DestroyProcess);
	SDL_DestroyProperties(properties);
	if (!process)
	{
		message = SDL_GetError();
		return false;
	}
	SDL_IOStream *input = SDL_GetProcessInput(process.get());
	const std::size_t bytes = words.size() * sizeof(words.front());
	const bool written = input && SDL_WriteIO(input, words.data(), bytes) == bytes;
	const bool closed = input && SDL_CloseIO(input);
	int exitCode = -1;
	const std::unique_ptr<char, decltype(&SDL_free)> output(
		static_cast<char *>(SDL_ReadProcess(process.get(), nullptr, &exitCode)), SDL_free);
	if (written && closed && output && exitCode == 0)
		return true;
	message = output && *output.get() ? output.get() : "spirv-val failed to validate input";
	return false;
}
#endif

Render::VertexLayoutDesc layoutFor(const RetailShader::Interface &vertex, bool positionOnly)
{
	Render::VertexLayoutDesc layout;
	std::uint32_t count = 0;
	for (const auto &input : vertex.inputs)
	{
		if (count >= Render::MaxVertexAttributes)
			break;
		if (positionOnly && !(input.usage == RetailShader::UsagePosition && input.usageIndex == 0))
			continue;
		layout.attributes[count] = {input.location, 0, count * 16, Render::AttributeFormat::Float4};
		++count;
	}
	layout.attributeCount = count;
	layout.streams[0].stride = std::max(count, 1u) * 16;
	layout.streamCount = 1;
	return layout;
}

double wallSeconds()
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double cpuSeconds()
{
	timespec now{};
	clock_gettime(CLOCK_THREAD_CPUTIME_ID, &now);
	return static_cast<double>(now.tv_sec) + static_cast<double>(now.tv_nsec) * 1e-9;
}

std::vector<const std::vector<std::uint8_t> *> programsOf(const RetailFX::Effect &effect, const RetailFX::State &state)
{
	std::vector<const std::vector<std::uint8_t> *> programs;
	if (state.resourceUsage == RetailFX::ResourceUsage::Program)
		programs.push_back(&state.resource);
	else if (state.resourceUsage == RetailFX::ResourceUsage::ArraySelector)
	{
		const auto parameter = std::find_if(effect.parameters.begin(), effect.parameters.end(),
			[&](const auto &item) { return item.value.name == state.parameterReference; });
		if (parameter != effect.parameters.end())
			for (const auto &element : parameter->value.elements)
				if (element.object && *element.object < effect.objects.size())
					programs.push_back(&effect.objects[*element.object]);
	}
	return programs;
}

}

bool DeviceCheck::open(std::string &error)
{
	m_device = Render::Create_Offscreen_Device(Render::Backend::DEVICE_CHECK_BACKEND, &error);
	if (!m_device)
		return false;
	m_pipelines = std::make_unique<Render::PipelineCache>([this](const Render::PipelineDesc &desc, std::string *reason) {
		const double wall = wallSeconds();
		const double cpu = cpuSeconds();
		const Render::PipelineId id = m_device->Create_Pipeline(desc, reason);
		timeCreation(wallSeconds() - wall, cpuSeconds() - cpu, true);
		return id;
	});
	return true;
}

void DeviceCheck::timeCreation(double wall, double cpu, bool pipeline)
{
	if (pipeline)
	{
		++m_times.pipelines;
		m_times.pipelineWall += wall;
		m_times.pipelineCpu += cpu;
	}
	else
	{
		++m_times.shaders;
		m_times.shaderWall += wall;
		m_times.shaderCpu += cpu;
	}
	m_times.longest = std::max(m_times.longest, wall);
}

DeviceTimes DeviceCheck::takeTimes()
{
	return std::exchange(m_times, DeviceTimes{});
}

Render::VertexLayoutId DeviceCheck::layout(const Render::VertexLayoutDesc &desc)
{
	for (const auto &[known, id] : m_layouts)
		if (Render::Same_Vertex_Layout(known, desc))
			return id;
	const Render::VertexLayoutId id = m_device->Create_Vertex_Layout(desc);
	if (id)
	{
		m_layouts.emplace_back(desc, id);
		m_pipelines->Name_Layout(id, desc);
	}
	return id;
}

Render::ShaderStamp DeviceCheck::stamp(const std::vector<std::uint32_t> &tokens)
{
	const RetailShader::CacheKey key = RetailShader::cacheKey(tokens, m_options);
	const Render::ShaderStamp stamp = {key.bytecode, key.check, key.tokens, key.options};
	m_programTokens.emplace(stamp, tokens);
	return stamp;
}

void DeviceCheck::indexEffect(const std::filesystem::path &file)
{
	std::ifstream stream(file, std::ios::binary);
	const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(stream)), {});
	std::string error;
	const auto effect = RetailFX::parse(bytes, error);
	if (!effect)
		return;
	for (const auto &technique : effect->techniques)
		for (const auto &pass : technique.passes)
			for (const auto &state : pass.states)
				if (state.operation == 146 || state.operation == 147)
					for (const auto *program : programsOf(*effect, state))
						stamp(RetailShader::tokensFromBytes(*program));
}

std::size_t DeviceCheck::indexPrograms(const std::vector<std::filesystem::path> &files)
{
	for (const auto &file : files)
		if (file.extension() == ".fxo")
			indexEffect(file);
	return m_programTokens.size();
}

const RetailShader::Translation *DeviceCheck::translated(const Render::ShaderStamp &stamp, std::string &error)
{
	if (const auto found = m_translations.find(stamp); found != m_translations.end())
		return &found->second;
	const auto tokens = m_programTokens.find(stamp);
	if (tokens == m_programTokens.end())
	{
		error = "no program for this stamp";
		return nullptr;
	}
	auto translation = RetailShader::translateToSpirv(tokens->second, m_options, error);
	if (!translation)
		return nullptr;
	return &m_translations.emplace(stamp, std::move(*translation)).first->second;
}

Render::RecipeWarmResult DeviceCheck::warmPipelines(const std::vector<Render::PipelineRecipe> &recipes)
{
	const auto resolveShader = [this](const Render::ShaderStamp &wanted) -> Render::ShaderId {
		std::string error;
		const RetailShader::Translation *translation = translated(wanted, error);
		Render::ShaderId id;
		if (!translation || !shader(*translation, "warm", &id))
			return {};
		m_pipelines->Name_Shader(id, wanted);
		return id;
	};
	const auto resolveLayout = [this](const Render::VertexLayoutDesc &desc) { return layout(desc); };
	std::vector<std::string> errors;
	const auto result = m_pipelines->Warm_Recipes(recipes, resolveShader, resolveLayout, &errors);
	for (const auto &error : errors)
		std::printf("fail\twarm\tdevice\tpipeline\t%s\n", firstLine(error).c_str());
	m_counts.failures += static_cast<unsigned>(errors.size());
	return result;
}

bool DeviceCheck::repeatPassPipelines()
{
	const auto before = m_pipelines->Stats();
	const std::uint32_t devicePipelines = m_device->Pipeline_Cache_Size();
	std::vector<std::string> errors;
	const std::size_t warmed = m_pipelines->Warm(m_passPipelines, &errors);
	unsigned missing = 0;
	for (const auto &desc : m_passPipelines)
	{
		std::string error;
		missing += !m_pipelines->Get(desc, &error);
	}
	const auto &after = m_pipelines->Stats();
	const bool unchanged = warmed == 0 && errors.empty() && missing == 0 && after.created == before.created &&
		m_device->Pipeline_Cache_Size() == devicePipelines;
	std::printf("pipeline-cache\tpass-requests=%zu\tcreated=%zu\tshared=%zu\trepeat-created=%zu\trepeat-device=%u\trepeat-missing=%u\t%s\n",
		m_passPipelines.size(), before.created, before.hits, after.created - before.created,
		m_device->Pipeline_Cache_Size() - devicePipelines, missing, unchanged ? "ok" : "fail");
	return unchanged;
}

void DeviceCheck::fail(const std::string &label, const std::string &stage, const std::string &message)
{
	std::printf("fail\t%s\tdevice\t%s\t%s\n", label.c_str(), stage.c_str(), firstLine(message).c_str());
	++m_counts.failures;
}

namespace
{

constexpr std::uint32_t opDecorate = 71;
constexpr std::uint32_t opMemberDecorate = 72;
constexpr std::uint32_t relaxedPrecision = 0;
constexpr std::uint32_t noContraction = 42;

unsigned precisionDecorations(const std::vector<std::uint32_t> &words)
{
	unsigned found = 0;
	for (std::size_t at = 5; at < words.size();)
	{
		const std::uint32_t count = words[at] >> 16;
		const std::uint32_t opcode = words[at] & 0xffffu;
		if (count == 0)
			break;
		const std::size_t decoration = opcode == opDecorate ? at + 2 : opcode == opMemberDecorate ? at + 3 : 0;
		if (decoration && decoration < words.size() &&
			(words[decoration] == relaxedPrecision || words[decoration] == noContraction))
			++found;
		at += count;
	}
	return found;
}

}

bool DeviceCheck::shader(const RetailShader::Translation &translation, const std::string &label, Render::ShaderId *id)
{
	const auto key = std::make_pair(spirvHash(translation.spirv), translation.shaderInterface.pixel);
	if (const auto found = m_shaders.find(key); found != m_shaders.end())
	{
		if (id)
			*id = found->second;
		return true;
	}
	Render::ShaderDesc desc;
	desc.stage = translation.shaderInterface.pixel ? Render::ShaderStage::Pixel : Render::ShaderStage::Vertex;
	desc.spirv = translation.spirv.data();
	desc.spirvWords = translation.spirv.size();
	desc.floatRegisters = translation.shaderInterface.floatConstantsUsed;
	desc.intRegisters = translation.shaderInterface.intConstantsUsed;
	desc.boolRegisters = translation.shaderInterface.boolConstantsUsed;
	desc.textureSlotMask = RetailShader::textureSlotMask(translation.shaderInterface);
	desc.label = label.c_str();
	std::string error;
	const double wall = wallSeconds();
	const double cpu = cpuSeconds();
	const Render::ShaderId shader = m_device->Create_Shader(desc, &error);
	timeCreation(wallSeconds() - wall, cpuSeconds() - cpu, false);
	if (!shader)
	{
		fail(label, "shader", error);
		return false;
	}
	++m_counts.shaders;
	m_counts.precisionDecorations += precisionDecorations(translation.spirv);
	m_shaders.emplace(key, shader);
	if (id)
		*id = shader;
	return true;
}

bool DeviceCheck::pipeline(const RetailShader::Translation &vertex, Render::ShaderId vertexId, Render::ShaderId pixelId,
	const RetailShader::PassState &state, bool positionOnly, const std::string &label)
{
	Render::PipelineDesc base;
	base.targets.colorCount = 1;
	base.targets.color[0] = Render::PixelFormat::BGRA8;
	base.targets.depth = Render::PixelFormat::Depth32FloatStencil8;
	std::vector<RetailPass::Issue> issues;
	Render::PipelineDesc desc = RetailPass::pipelineFor(state, base, &issues);
	for (const auto &issue : issues)
		std::printf("issue\t%s\t%s\t%s\n", label.c_str(), issue.state, issue.reason.c_str());
	desc.vertexShader = vertexId;
	desc.pixelShader = pixelId;
	desc.vertexLayout = layout(layoutFor(vertex.shaderInterface, positionOnly));
	desc.topology = Render::Topology::TriangleList;
	desc.label = label.c_str();
	std::string error;
	if (!m_pipelines->Get(desc, &error))
	{
		fail(label, positionOnly ? "pipeline-missing-inputs" : "pipeline", error);
		return false;
	}
	desc.label = nullptr;
	m_passPipelines.push_back(desc);
	++m_counts.pipelines;
	return true;
}

void DeviceCheck::effect(const std::filesystem::path &file)
{
	std::ifstream stream(file, std::ios::binary);
	const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(stream)), {});
	std::string error;
	const auto effect = RetailFX::parse(bytes, error);
	if (!effect)
		return;
	const std::string name = file.stem().string();
	const auto parameterDefault = [&](std::string_view parameter) -> std::optional<RetailFX::ParameterValue> {
		for (const auto &item : effect->parameters)
			if (item.value.name == parameter)
				return RetailFX::ParameterValue{RetailFX::stateValueType(item.value.type), item.value.words};
		return std::nullopt;
	};
	for (const auto &technique : effect->techniques)
		for (std::size_t passIndex = 0; passIndex < technique.passes.size(); ++passIndex)
		{
			const auto &pass = technique.passes[passIndex];
			const std::string label = name + ":" + technique.name + "/" + std::to_string(passIndex);
			const auto prepared = RetailFX::preparePass(pass, error);
			if (!prepared)
			{
				fail(label, "pass", error);
				continue;
			}
			const auto record = RetailFX::evaluatePass(*prepared,
				[](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {}, parameterDefault, error);
			if (!record)
			{
				fail(label, "pass", error);
				continue;
			}
			std::vector<RetailShader::Translation> vertices, pixels;
			std::vector<Render::ShaderStamp> vertexStamps, pixelStamps;
			for (const auto &state : pass.states)
			{
				if (state.operation != 146 && state.operation != 147)
					continue;
				for (const auto *program : programsOf(*effect, state))
				{
					const Render::ShaderStamp programStamp = stamp(RetailShader::tokensFromBytes(*program));
					const RetailShader::Translation *translation = translated(programStamp, error);
					if (!translation)
					{
						fail(label, "translate", error);
						continue;
					}
					(state.operation == 146 ? vertices : pixels).push_back(*translation);
					(state.operation == 146 ? vertexStamps : pixelStamps).push_back(programStamp);
				}
			}
			if (vertices.empty())
				continue;
			std::vector<Render::ShaderId> vertexIds(vertices.size()), pixelIds(pixels.size());
			for (std::size_t i = 0; i < vertices.size(); ++i)
				if (shader(vertices[i], label + " vs" + std::to_string(i), &vertexIds[i]))
					m_pipelines->Name_Shader(vertexIds[i], vertexStamps[i]);
			for (std::size_t i = 0; i < pixels.size(); ++i)
				if (shader(pixels[i], label + " ps" + std::to_string(i), &pixelIds[i]))
					m_pipelines->Name_Shader(pixelIds[i], pixelStamps[i]);
			const Render::ShaderId firstPixel = pixelIds.empty() ? Render::ShaderId{} : pixelIds[0];
			for (std::size_t i = 0; i < vertices.size(); ++i)
			{
				if (!vertexIds[i] || (!pixelIds.empty() && !firstPixel))
					continue;
				const std::string pair = label + " vs" + std::to_string(i) + "+ps0";
				pipeline(vertices[i], vertexIds[i], firstPixel, record->state, false, pair);
				pipeline(vertices[i], vertexIds[i], firstPixel, record->state, true, pair);
			}
			for (std::size_t i = 1; i < pixels.size(); ++i)
				if (vertexIds[0] && pixelIds[i])
					pipeline(vertices[0], vertexIds[0], pixelIds[i], record->state, false, label + " vs0+ps" + std::to_string(i));
		}
}

void DeviceCheck::fixedCaptures(const std::filesystem::path &folder)
{
	std::vector<std::filesystem::path> captures;
	for (const auto &entry : std::filesystem::directory_iterator(folder))
		if (entry.is_regular_file() && isFixedCapture(entry.path().string()))
			captures.push_back(entry.path());
	std::sort(captures.begin(), captures.end());
	for (const auto &path : captures)
	{
		std::string error;
		const auto capture = readFixedCapture(path.string(), error);
		if (!capture)
		{
			fail(path.filename().string(), "capture", error);
			continue;
		}
		fixedDraw(capture->state, capture->ps, path.filename().string());
		if (const auto plain = withoutLeftoverTransforms(capture->state))
			fixedDraw(*plain, capture->ps, "synthetic:" + path.filename().string() + "-plain-texcoords");
	}
	for (const auto &draw : syntheticFixedDraws())
		fixedDraw(draw.state, {}, draw.name);
}

void DeviceCheck::fixedDraw(const RetailShader::FixedDrawState &state, const std::vector<uint32_t> &ps, const std::string &label)
{
	std::string error;
	const bool pixelFixed = ps.empty();
	const auto vertexKey = RetailShader::fixedVertexKey(state, pixelFixed, error);
	const auto pixelKey = pixelFixed ? RetailShader::fixedPixelKey(state, error) : std::nullopt;
	if (!vertexKey || (pixelFixed && !pixelKey))
	{
		fail(label, "fixed-key", error);
		return;
	}
	const auto keys = std::make_pair(RetailShader::fixedKeyHash(*vertexKey),
		pixelFixed ? RetailShader::fixedKeyHash(*pixelKey) : RetailShader::bytecodeHash(ps));
	if (!m_fixedSeen.insert(keys).second)
		return;
	auto vertex = RetailShader::fixedVertexShader(*vertexKey, error, m_options);
	auto pixel = pixelFixed ? RetailShader::fixedPixelShader(*pixelKey, error, m_options)
							: RetailShader::translateToSpirv(ps, m_options, error);
	if (!vertex || !pixel)
	{
		fail(label, "fixed-translate", error);
		return;
	}
	for (auto *translation : {&*vertex, &*pixel})
		if (translation->spirv.empty())
		{
			auto spirv = RetailShader::spirvFromGlsl(translation->text, translation->shaderInterface.pixel, error);
			if (spirv)
				translation->spirv = std::move(*spirv);
		}
	if (vertex->spirv.empty() || pixel->spirv.empty())
	{
		fail(label, "fixed-spirv", error);
		return;
	}
	++m_counts.fixedKeys;
	Render::ShaderId vertexId, pixelId;
	if (!shader(*vertex, label + " ff-vs", &vertexId) || !shader(*pixel, label + " ff-ps", &pixelId))
		return;
	RetailShader::FixedVertexKey clipKey = *vertexKey;
	clipKey.clipPlanes = clipKey.position != RetailShader::PositionKind::Screen;
	if (clipKey.clipPlanes && !vertexKey->clipPlanes)
	{
		auto clip = RetailShader::fixedVertexShader(clipKey, error, m_options);
		if (!clip || !RetailShader::finishWithSpirv(*clip, false, error))
			fail(label, "fixed-clip", error);
		else
			shader(*clip, label + " ff-vs-clip");
	}
	pipeline(*vertex, vertexId, pixelId, RetailShader::PassState{}, false, label + " ff");
}


bool DeviceCheck::missingInputDraw()
{
	const char *vertexSource = "#version 450\nlayout(location = 0) in vec4 position;\nlayout(location = 1) in vec4 color;\n"
		"layout(location = 0) out vec4 shade;\nvoid main() { shade = color; gl_Position = position; }\n";
	Render::VertexLayoutDesc layout;
	layout.attributes[0] = {0, 0, 0, Render::AttributeFormat::Float4};
	layout.attributeCount = 1;
	layout.streams[0].stride = 16;
	layout.streamCount = 1;
	const std::uint8_t expected[4] = {0, 0, 0, 255};
	return inputDraw("missing-input-draw", vertexSource, layout, {}, 0, expected);
}

bool DeviceCheck::integerInputDraws()
{
	struct Case
	{
		const char *label;
		Render::AttributeFormat format;
		std::uint8_t bytes[8];
		const char *shade;
		std::uint8_t expected[4];
	};
	const Case cases[] = {
		{"ubyte4-input-draw", Render::AttributeFormat::UByte4, {10, 20, 200, 255}, "value / 255.0", {10, 20, 200, 255}},
		{"color-bgra8-input-draw", Render::AttributeFormat::ColorBGRA8, {10, 20, 200, 128}, "value", {200, 20, 10, 128}},
		{"short2-input-draw", Render::AttributeFormat::Short2, {0x2c, 0x01, 0x9c, 0xff}, "vec4((value.xy + 400.0) / 1000.0, 0.0, 1.0)",
			{178, 77, 0, 255}},
		{"short4-input-draw", Render::AttributeFormat::Short4, {0x2c, 0x01, 0x9c, 0xff, 0x00, 0x00, 0xe8, 0x03},
			"(value + 400.0) / 1400.0", {128, 55, 73, 255}},
	};
	bool passed = true;
	for (const auto &test : cases)
	{
		const std::string vertexSource = std::string("#version 450\nlayout(location = 0) in vec4 position;\n"
			"layout(location = 1) in vec4 value;\nlayout(location = 0) out vec4 shade;\n"
			"void main() { shade = ") + test.shade + "; gl_Position = position; }\n";
		Render::VertexLayoutDesc layout;
		layout.attributes[0] = {0, 0, 0, Render::AttributeFormat::Float4};
		layout.attributes[1] = {1, 0, 16, test.format};
		layout.attributeCount = 2;
		layout.streams[0].stride = 24;
		layout.streamCount = 1;
		passed &= inputDraw(test.label, vertexSource.c_str(), layout, test.bytes, sizeof(test.bytes), test.expected);
	}
	return passed;
}

bool DeviceCheck::inputDraw(const std::string &label, const char *vertexSource, const Render::VertexLayoutDesc &layout,
	const std::uint8_t *attribute, std::uint32_t attributeBytes, const std::uint8_t expected[4])
{
	const char *pixelSource = "#version 450\nlayout(location = 0) in vec4 shade;\nlayout(location = 0) out vec4 target;\n"
		"void main() { target = shade; }\n";
	std::string error;
	const auto vertexSpirv = RetailShader::spirvFromGlsl(vertexSource, false, error);
	const auto pixelSpirv = vertexSpirv ? RetailShader::spirvFromGlsl(pixelSource, true, error) : std::nullopt;
	if (!pixelSpirv)
	{
		fail(label, "glsl", error);
		return false;
	}
	Render::ShaderDesc vertexDesc;
	vertexDesc.stage = Render::ShaderStage::Vertex;
	vertexDesc.spirv = vertexSpirv->data();
	vertexDesc.spirvWords = vertexSpirv->size();
	Render::ShaderDesc pixelDesc = vertexDesc;
	pixelDesc.stage = Render::ShaderStage::Pixel;
	pixelDesc.spirv = pixelSpirv->data();
	pixelDesc.spirvWords = pixelSpirv->size();
	const Render::ShaderId vertex = m_device->Create_Shader(vertexDesc, &error);
	const Render::ShaderId pixel = vertex ? m_device->Create_Shader(pixelDesc, &error) : Render::ShaderId{};
	if (!pixel)
	{
		fail(label, "shader", error);
		return false;
	}
	Render::PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	desc.raster.cull = Render::CullMode::None;
	desc.vertexLayout = m_device->Create_Vertex_Layout(layout);
	desc.targets.colorCount = 1;
	desc.targets.color[0] = Render::PixelFormat::BGRA8;
	const Render::PipelineId pipeline = m_device->Create_Pipeline(desc, &error);
	if (!pipeline)
	{
		fail(label, "pipeline", error);
		return false;
	}
	const float corners[3][4] = {{-1.0f, -1.0f, 0.5f, 1.0f}, {3.0f, -1.0f, 0.5f, 1.0f}, {-1.0f, 3.0f, 0.5f, 1.0f}};
	const std::uint32_t stride = layout.streams[0].stride;
	std::vector<std::uint8_t> vertices(stride * 3, 0);
	for (std::size_t i = 0; i < 3; ++i)
	{
		std::memcpy(vertices.data() + i * stride, corners[i], sizeof(corners[i]));
		if (attributeBytes)
			std::memcpy(vertices.data() + i * stride + 16, attribute, attributeBytes);
	}
	Render::BufferDesc bufferDesc;
	bufferDesc.bytes = static_cast<std::uint32_t>(vertices.size());
	bufferDesc.initialData = vertices.data();
	const Render::BufferId buffer = m_device->Create_Buffer(bufferDesc);
	Render::TextureDesc targetDesc;
	targetDesc.format = Render::PixelFormat::BGRA8;
	targetDesc.width = 4;
	targetDesc.height = 4;
	targetDesc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::CopySource;
	const Render::TextureId target = m_device->Create_Texture(targetDesc);
	m_device->Begin_Frame();
	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = Render::LoadAction::Clear;
	pass.color[0].clearColor[0] = 1.0f;
	pass.color[0].clearColor[3] = 1.0f;
	m_device->Begin_Pass(pass);
	m_device->Set_Pipeline(pipeline);
	m_device->Set_Viewport({0.0f, 0.0f, 4.0f, 4.0f, 0.0f, 1.0f});
	const Render::VertexBufferBinding binding{buffer, 0};
	m_device->Set_Vertex_Buffers(0, &binding, 1);
	Render::DrawArguments draw;
	draw.vertexCount = 3;
	m_device->Draw(draw);
	m_device->End_Pass();
	std::vector<std::uint8_t> pixels;
	if (!readPixels(target, 4, 4, pixels))
	{
		fail(label, "readback", "no readback");
		return false;
	}
	for (std::size_t i = 0; i < 16; ++i)
	{
		const std::uint8_t rgba[4] = {pixels[i * 4 + 2], pixels[i * 4 + 1], pixels[i * 4], pixels[i * 4 + 3]};
		for (std::size_t channel = 0; channel < 4; ++channel)
			if (std::abs(int(rgba[channel]) - int(expected[channel])) > 1)
			{
				fail(label, "pixel", "pixel " + std::to_string(i) + " is " + std::to_string(rgba[0]) + " " +
					std::to_string(rgba[1]) + " " + std::to_string(rgba[2]) + " " + std::to_string(rgba[3]) + ", expected " +
					std::to_string(expected[0]) + " " + std::to_string(expected[1]) + " " + std::to_string(expected[2]) + " " +
					std::to_string(expected[3]));
				return false;
			}
	}
	return true;
}

bool DeviceCheck::readPixels(Render::TextureId target, std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t> &pixels)
{
	Render::TextureRegion region;
	region.width = width;
	region.height = height;
	const Render::ReadbackId readback = m_device->Read_Texture(target, region);
	m_device->End_Frame();
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!m_device->Readback_Ready(readback) && std::chrono::steady_clock::now() < end)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	pixels.assign(width * height * 4, 0);
	return m_device->Take_Readback(readback, pixels.data(), width * 4);
}

bool DeviceCheck::postPasses()
{
	std::string error;
	auto vertex = RetailShader::postQuadVertex(m_options);
	if (!RetailShader::finishWithSpirv(vertex, false, error))
	{
		fail("post-quad", "glsl", error);
		return false;
	}
	Render::ShaderId vertexId;
	if (!shader(vertex, "post-quad vs", &vertexId))
		return false;
	const std::pair<const char *, std::span<const std::uint32_t>> passes[] = {{"BloomExtract", bloomExtractTokens},
		{"BloomBlur4Tap", bloomBlur4TapTokens}, {"BloomCompositeHDR", bloomCompositeHdrTokens}, {"Copy", postCopyTokens},
		{"BloomComposite", bloomCompositeTokens}, {"ToneMapOnly", toneMapOnlyTokens}, {"FXAA", postFxaaTokens},
		{"GlowBlur4Tap", glowBlur4TapTokens}, {"ColorLookupAtlas", colorLookupAtlasTokens}};
	const Render::VertexLayoutId layout = m_device->Create_Vertex_Layout(Render::VertexLayoutDesc{});
	Render::PipelineId copy;
	bool built = true;
	for (const auto &[name, tokens] : passes)
	{
		const std::string label = std::string("post ") + name;
		auto pixel = RetailShader::handWrittenShader(tokens, error, m_options);
		if (!pixel || !RetailShader::finishWithSpirv(*pixel, true, error))
		{
			fail(label, "post-pixel", error);
			built = false;
			continue;
		}
		Render::ShaderId pixelId;
		if (!shader(*pixel, label + " ps", &pixelId))
		{
			built = false;
			continue;
		}
		Render::PipelineDesc desc;
		desc.vertexShader = vertexId;
		desc.pixelShader = pixelId;
		desc.vertexLayout = layout;
		desc.raster.cull = Render::CullMode::None;
		desc.depthStencil.depthTest = false;
		desc.depthStencil.depthWrite = false;
		desc.targets.colorCount = 1;
		desc.targets.color[0] = Render::PixelFormat::BGRA8;
		desc.label = label.c_str();
		const Render::PipelineId pipeline = m_device->Create_Pipeline(desc, &error);
		if (!pipeline)
		{
			fail(label, "pipeline", error);
			built = false;
			continue;
		}
		++m_counts.pipelines;
		++m_counts.postPasses;
		if (std::string_view(name) == "Copy")
			copy = pipeline;
	}
	return built && copy && postCopyDraw(copy);
}

namespace
{

std::vector<std::uint8_t> quadSource(std::uint32_t width, std::uint32_t height)
{
	std::vector<std::uint8_t> source(width * height * 4);
	for (std::uint32_t i = 0; i < width * height; ++i)
	{
		source[i * 4] = static_cast<std::uint8_t>(i * 5);
		source[i * 4 + 1] = static_cast<std::uint8_t>(255 - i * 3);
		source[i * 4 + 2] = static_cast<std::uint8_t>((i % width) * 30);
		source[i * 4 + 3] = static_cast<std::uint8_t>((i / width) * 40 + 15);
	}
	return source;
}

}

bool DeviceCheck::quadPixels(const std::string &label, Render::PipelineId pipeline, const std::vector<float> &pixelUniforms,
	const std::vector<std::uint8_t> &source, std::vector<std::uint8_t> &pixels)
{
	Render::TextureDesc sourceDesc;
	sourceDesc.format = Render::PixelFormat::BGRA8;
	sourceDesc.width = quadWidth;
	sourceDesc.height = quadHeight;
	const Render::TextureId texture = m_device->Create_Texture(sourceDesc);
	Render::TextureRegion region;
	region.width = quadWidth;
	region.height = quadHeight;
	m_device->Upload_Texture(texture, region, source.data(), quadWidth * 4, quadWidth * quadHeight * 4);
	Render::TextureDesc targetDesc = sourceDesc;
	targetDesc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::CopySource;
	const Render::TextureId target = m_device->Create_Texture(targetDesc);
	Render::SamplerDesc samplerDesc;
	samplerDesc.addressU = Render::AddressMode::Clamp;
	samplerDesc.addressV = Render::AddressMode::Clamp;
	samplerDesc.mipFilter = Render::MipFilter::None;
	const Render::SamplerId sampler = m_device->Create_Sampler(samplerDesc);

	std::vector<float> vertexUniforms(256, 0.0f);
	vertexUniforms[RetailShader::postQuadShiftRegister * 4] = 1.0f / quadWidth;
	vertexUniforms[RetailShader::postQuadShiftRegister * 4 + 1] = 1.0f / quadHeight;
	std::vector<float> pixelBlock = pixelUniforms;
	pixelBlock.resize(256, 0.0f);
	Render::BufferDesc vertexBuffer;
	vertexBuffer.usage = Render::BufferUsage::Uniform;
	vertexBuffer.bytes = static_cast<std::uint32_t>(vertexUniforms.size() * sizeof(float));
	vertexBuffer.initialData = vertexUniforms.data();
	Render::BufferDesc pixelBuffer = vertexBuffer;
	pixelBuffer.initialData = pixelBlock.data();
	const Render::BufferId vertexId = m_device->Create_Buffer(vertexBuffer);
	const Render::BufferId pixelId = m_device->Create_Buffer(pixelBuffer);

	m_device->Begin_Frame();
	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = target;
	pass.color[0].load = Render::LoadAction::Clear;
	m_device->Begin_Pass(pass);
	m_device->Set_Pipeline(pipeline);
	m_device->Set_Viewport({0.0f, 0.0f, float(quadWidth), float(quadHeight), 0.0f, 1.0f});
	m_device->Set_Uniforms(Render::ShaderStage::Vertex, {vertexId, 0, vertexBuffer.bytes});
	m_device->Set_Uniforms(Render::ShaderStage::Pixel, {pixelId, 0, pixelBuffer.bytes});
	const Render::TextureBinding binding{texture, sampler};
	m_device->Set_Textures(Render::ShaderStage::Pixel, 0, &binding, 1);
	Render::DrawArguments draw;
	draw.vertexCount = 3;
	m_device->Draw(draw);
	m_device->End_Pass();
	if (!readPixels(target, quadWidth, quadHeight, pixels))
	{
		fail(label, "readback", "no readback");
		return false;
	}
	return true;
}

Render::PipelineId DeviceCheck::quadPipeline(const std::string &label, Render::ShaderId vertex, Render::ShaderId pixel)
{
	Render::PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	desc.vertexLayout = m_device->Create_Vertex_Layout(Render::VertexLayoutDesc{});
	desc.raster.cull = Render::CullMode::None;
	desc.depthStencil.depthTest = false;
	desc.depthStencil.depthWrite = false;
	desc.targets.colorCount = 1;
	desc.targets.color[0] = Render::PixelFormat::BGRA8;
	desc.label = label.c_str();
	std::string error;
	const Render::PipelineId pipeline = m_device->Create_Pipeline(desc, &error);
	if (!pipeline)
		fail(label, "pipeline", error);
	return pipeline;
}

bool DeviceCheck::postCopyDraw(Render::PipelineId copy)
{
	const auto source = quadSource(quadWidth, quadHeight);
	std::vector<std::uint8_t> pixels;
	if (!quadPixels("post-copy-draw", copy, {}, source, pixels))
		return false;
	for (std::uint32_t i = 0; i < quadWidth * quadHeight; ++i)
		for (std::uint32_t channel = 0; channel < 4; ++channel)
			if (pixels[i * 4 + channel] != source[i * 4 + channel])
			{
				fail("post-copy-draw", "pixel", "pixel " + std::to_string(i % quadWidth) + "," + std::to_string(i / quadWidth) +
					" channel " + std::to_string(channel) + " is " + std::to_string(pixels[i * 4 + channel]) + ", source texel is " +
					std::to_string(source[i * 4 + channel]));
				return false;
			}
	return true;
}

bool DeviceCheck::validSpirv(const std::string &label, const std::vector<std::uint32_t> &words)
{
#if defined(GENERALSX_RENDER_VULKAN)
	for (const char *version : {"1.0", "1.3"})
	{
		std::string message;
		if (!validateSpirv((std::string("vulkan") + version).c_str(), words, message))
		{
			fail(label, std::string("spirv-val-") + version, message);
			return false;
		}
	}
#else
	for (const auto environment : {SPV_ENV_VULKAN_1_0, SPV_ENV_VULKAN_1_3})
	{
		spvtools::SpirvTools tools(environment);
		std::string message;
		tools.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
			if (message.empty())
				message = text;
		});
		if (!tools.Validate(words))
		{
			fail(label, environment == SPV_ENV_VULKAN_1_0 ? "spirv-val-1.0" : "spirv-val-1.3", message);
			return false;
		}
	}
#endif
	return true;
}

bool DeviceCheck::builderDraw()
{
	const auto sample = ShaderTrial::builderSample();
	if (!validSpirv("builder vs", sample.vertex) || !validSpirv("builder ps", sample.pixel))
		return false;
	std::string error;
	auto glslVertex = RetailShader::postQuadVertex(RetailShader::Options{.spirvWriter = RetailShader::SpirvWriter::Glslang});
	const auto glslPixel = RetailShader::spirvFromGlsl(sample.pixelGlsl, true, error);
	if (!RetailShader::finishWithSpirv(glslVertex, false, error) || !glslPixel)
	{
		fail("builder twin", "glsl", error);
		return false;
	}
	const auto create = [&](const std::vector<std::uint32_t> &words, bool pixel, std::uint32_t registers, const char *label) {
		Render::ShaderDesc desc;
		desc.stage = pixel ? Render::ShaderStage::Pixel : Render::ShaderStage::Vertex;
		desc.spirv = words.data();
		desc.spirvWords = words.size();
		desc.floatRegisters = registers;
		desc.textureSlotMask = pixel ? 1u : 0u;
		desc.label = label;
		std::string message;
		const Render::ShaderId id = m_device->Create_Shader(desc, &message);
		if (!id)
			fail(label, "shader", message);
		return id;
	};
	const std::uint32_t vertexRegisters = RetailShader::postQuadShiftRegister + 1;
	const Render::ShaderId builderVertex = create(sample.vertex, false, vertexRegisters, "builder vs");
	const Render::ShaderId builderPixel = create(sample.pixel, true, ShaderTrial::builderSampleRegisters, "builder ps");
	const Render::ShaderId twinVertex = create(glslVertex.spirv, false, vertexRegisters, "builder twin vs");
	const Render::ShaderId twinPixel = create(*glslPixel, true, ShaderTrial::builderSampleRegisters, "builder twin ps");
	if (!builderVertex || !builderPixel || !twinVertex || !twinPixel)
		return false;
	const Render::PipelineId builder = quadPipeline("builder pipeline", builderVertex, builderPixel);
	const Render::PipelineId twin = quadPipeline("builder twin pipeline", twinVertex, twinPixel);
	if (!builder || !twin)
		return false;
	const std::vector<float> constants{0.1f, 0.2f, 0.0f, 0.0f, 0.25f, 0.1f, 0.0f, 0.0f, 0.15f, 0.05f, 0.0f, 0.0f, 0.2f, 0.0f,
		0.0f, 0.0f};
	const auto source = quadSource(quadWidth, quadHeight);
	std::vector<std::uint8_t> builderPixels, twinPixels;
	if (!quadPixels("builder draw", builder, constants, source, builderPixels) ||
		!quadPixels("builder twin draw", twin, constants, source, twinPixels))
		return false;
	std::uint32_t written = 0;
	for (std::uint32_t i = 0; i < quadWidth * quadHeight; ++i)
	{
		written += builderPixels[i * 4 + 3] != 0;
		for (std::uint32_t channel = 0; channel < 4; ++channel)
			if (builderPixels[i * 4 + channel] != twinPixels[i * 4 + channel])
			{
				fail("builder draw", "pixel", "pixel " + std::to_string(i % quadWidth) + "," + std::to_string(i / quadWidth) +
					" channel " + std::to_string(channel) + " is " + std::to_string(builderPixels[i * 4 + channel]) +
					", glslang twin gives " + std::to_string(twinPixels[i * 4 + channel]));
				return false;
			}
	}
	if (written == 0 || written == quadWidth * quadHeight)
	{
		fail("builder draw", "coverage", "discard kept " + std::to_string(written) + " of " +
			std::to_string(quadWidth * quadHeight) + " pixels");
		return false;
	}
	m_builderPixels = written;
	return true;
}

}
