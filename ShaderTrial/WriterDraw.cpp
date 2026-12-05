#include "WriterDraw.h"

#include "ProbePatch.h"
#include "SpirvReflect.h"

#include "RetailShader/Spirv.h"
#include "RetailShader/SpirvBuilder.h"

#include <spirv-tools/libspirv.hpp>

#include <bit>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <thread>

namespace ShaderTrial
{

namespace
{

namespace Spv = RetailShader::Spirv;

constexpr uint32_t targetCount = 4;
constexpr uint32_t pixelCount = probeGridWidth * probeGridHeight;
constexpr float clearValue = -7777.0f;

uint32_t mixSeed(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9e3779b1u ^ (b + 0x7f4a7c15u + (a << 6) + (a >> 2));
	h ^= h >> 15;
	h *= 0x2c1b3c6du;
	h ^= h >> 12;
	h *= 0x297a2d39u;
	h ^= h >> 15;
	return h;
}

float unit(uint32_t hash)
{
	return static_cast<float>(hash >> 8) / static_cast<float>(1u << 24);
}

float edgeValue(uint32_t hash)
{
	static const float specials[] = {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(),
		-std::numeric_limits<float>::infinity(), -0.0f, 0.0f, 3.0e38f, -1.0e-38f, std::numeric_limits<float>::denorm_min(),
		65504.0f, -65504.0f, 1.0f, -1.0f, 0.5f, 1.0e-7f};
	const uint32_t pick = hash % 24;
	if (pick < std::size(specials))
		return specials[pick];
	return (unit(mixSeed(hash, 7)) * 2.0f - 1.0f) * 1.0e6f;
}

float seededFloat(Seed seed, uint32_t a, uint32_t b)
{
	const uint32_t hash = mixSeed(mixSeed(a, b), static_cast<uint32_t>(seed) + 11);
	if (seed == Seed::Edge)
		return edgeValue(hash);
	if (seed == Seed::Gentle || seed == Seed::Bright)
		return unit(hash);
	return unit(hash) * 4.0f - 2.0f;
}

std::vector<uint8_t> uniformBytes(const RetailShader::Interface &interface, Seed seed, FixedState fixedState)
{
	RetailShader::Constants constants;
	const uint32_t stage = interface.pixel ? 1 : 0;
	for (uint32_t r = 0; r < RetailShader::floatConstantCount; ++r)
		for (uint32_t c = 0; c < 4; ++c)
			constants.c[r][c] = seededFloat(seed, stage * 4096 + r, c);
	for (uint32_t r = 0; r < RetailShader::intConstantCount; ++r)
	{
		const uint32_t hash = mixSeed(stage * 64 + r, 99);
		constants.i[r][0] = static_cast<int32_t>(1 + hash % 3);
		constants.i[r][1] = static_cast<int32_t>((hash >> 4) % 3);
		constants.i[r][2] = static_cast<int32_t>(1 + (hash >> 8) % 2);
		constants.i[r][3] = 0;
	}
	constants.boolMask = mixSeed(stage, 1234 + static_cast<uint32_t>(seed));
	switch (seed)
	{
		case Seed::Plain:
			constants.setAlphaTest(true, RetailShader::CompareFunction::Greater, 110);
			break;
		case Seed::Edge:
			break;
		case Seed::Gentle:
			constants.setAlphaTest(true, RetailShader::CompareFunction::LessEqual, 100);
			break;
		case Seed::Bright:
			constants.setAlphaTest(true, RetailShader::CompareFunction::GreaterEqual, 255);
			break;
	}
	const float fogModes[] = {1.0f, 4.0f, 3.0f, 2.0f};
	constants.fixed.fog[0] = fogModes[static_cast<uint32_t>(seed)];
	constants.fixed.fog[1] = seed == Seed::Edge ? seededFloat(seed, 800 + stage, 1) : 0.0f;
	constants.fixed.fog[2] = seed == Seed::Edge ? seededFloat(seed, 800 + stage, 2) : 2.0f;
	constants.fixed.fog[3] = seed == Seed::Edge ? seededFloat(seed, 800 + stage, 3) : 0.7f;
	switch (fixedState)
	{
		case FixedState::Seeded: break;
		case FixedState::AlphaNever: constants.setAlphaTest(true, RetailShader::CompareFunction::Never, 0); break;
		case FixedState::AlphaLess: constants.setAlphaTest(true, RetailShader::CompareFunction::Less, 128); break;
		case FixedState::AlphaEqual: constants.setAlphaTest(true, RetailShader::CompareFunction::Equal, 0); break;
		case FixedState::AlphaNotEqual: constants.setAlphaTest(true, RetailShader::CompareFunction::NotEqual, 255); break;
		case FixedState::AlphaAlways: constants.setAlphaTest(true, RetailShader::CompareFunction::Always, 0); break;
		case FixedState::FogFlat:
			constants.fixed.fog[0] = 4.0f;
			constants.fixed.fog[1] = 1.25f;
			constants.fixed.fog[2] = 1.25f;
			break;
	}
	for (uint32_t c = 0; c < 4; ++c)
	{
		constants.fixed.fogColor[c] = unit(mixSeed(700 + stage, c));
		for (uint32_t s = 0; s < RetailShader::bumpStageCount; ++s)
		{
			constants.fixed.bumpMatrix[s][c] = seededFloat(seed, 900 + s, c) * 0.25f;
			constants.fixed.bumpLuminance[s][c] = seededFloat(seed, 950 + s, c) * 0.5f;
		}
	}
	const RetailShader::UniformLayout layout{interface.floatConstantsUsed, interface.intConstantsUsed,
		interface.boolConstantsUsed};
	auto bytes = constants.pack(layout);
	for (uint32_t i = 0; i < RetailShader::clipPlaneSlots * 4; ++i)
	{
		const float value = seededFloat(seed, 1000 + i, stage);
		const auto *raw = reinterpret_cast<const uint8_t *>(&value);
		bytes.insert(bytes.end(), raw, raw + sizeof(value));
	}
	return bytes;
}

constexpr uint32_t decorationFlat = 14;

void flatCapture(Spv::Module &module, Spv::Id id, const StageVariable &variable)
{
	module.decorate(id, Spv::Decoration::Location, {variable.location});
	module.decorate(id, static_cast<Spv::Decoration>(decorationFlat));
}

void copyDecorations(Spv::Module &module, Spv::Id id, const StageVariable &variable)
{
	module.decorate(id, Spv::Decoration::Location, {variable.location});
	for (const auto &decoration : variable.decorations)
		module.decorate(id, static_cast<Spv::Decoration>(decoration[0]),
			std::vector<uint32_t>(decoration.begin() + 1, decoration.end()));
}

Spv::Id vectorOf(Spv::Module &module, uint32_t components)
{
	return components == 1 ? module.typeFloat() : module.typeVector(module.typeFloat(), components);
}

std::vector<uint32_t> feederVertex(const std::vector<StageVariable> &inputs, Seed seed)
{
	Spv::Module module;
	module.capability(Spv::Capability::Shader);
	const Spv::Id f32 = module.typeFloat();
	const Spv::Id i32 = module.typeInt();
	const Spv::Id vec4 = module.typeVector(f32, 4);
	const Spv::Id index = module.globalVariable(module.typePointer(Spv::StorageClass::Input, i32), Spv::StorageClass::Input);
	module.decorate(index, Spv::Decoration::BuiltIn, {static_cast<uint32_t>(Spv::BuiltIn::VertexIndex)});
	const Spv::Id position = module.globalVariable(module.typePointer(Spv::StorageClass::Output, vec4), Spv::StorageClass::Output);
	module.decorate(position, Spv::Decoration::BuiltIn, {static_cast<uint32_t>(Spv::BuiltIn::Position)});
	std::vector<Spv::Id> interface{index, position};
	std::vector<Spv::Id> outputs;
	for (const auto &input : inputs)
	{
		const Spv::Id type = vectorOf(module, input.components);
		const Spv::Id id = module.globalVariable(module.typePointer(Spv::StorageClass::Output, type), Spv::StorageClass::Output);
		copyDecorations(module, id, input);
		outputs.push_back(id);
		interface.push_back(id);
	}
	const Spv::Id voidType = module.typeVoid();
	const Spv::Id main = module.beginFunction(voidType, module.typeFunction(voidType, {}));
	module.label();
	const Spv::Id vertex = module.op(Spv::Op::Load, i32, {index});
	const Spv::Id cornerX = module.op(Spv::Op::ConvertSToF, f32,
		{module.op(Spv::Op::BitwiseAnd, i32,
			{module.op(Spv::Op::ShiftLeftLogical, i32, {vertex, module.constantInt(1)}), module.constantInt(2)})});
	const Spv::Id cornerY = module.op(Spv::Op::ConvertSToF, f32, {module.op(Spv::Op::BitwiseAnd, i32, {vertex, module.constantInt(2)})});
	const Spv::Id two = module.constantFloat(2.0f), one = module.constantFloat(1.0f);
	const Spv::Id x = module.op(Spv::Op::FSub, f32, {module.op(Spv::Op::FMul, f32, {cornerX, two}), one});
	const Spv::Id y = module.op(Spv::Op::FSub, f32, {module.op(Spv::Op::FMul, f32, {cornerY, two}), one});
	const Spv::Id w = module.op(Spv::Op::FAdd, f32,
		{module.op(Spv::Op::FAdd, f32, {one, module.op(Spv::Op::FMul, f32, {cornerX, module.constantFloat(0.3f)})}),
			module.op(Spv::Op::FMul, f32, {cornerY, module.constantFloat(0.2f)})});
	module.opVoid(Spv::Op::Store, {position, module.op(Spv::Op::CompositeConstruct, vec4,
		{module.op(Spv::Op::FMul, f32, {x, w}), module.op(Spv::Op::FMul, f32, {y, w}),
			module.op(Spv::Op::FMul, f32, {module.constantFloat(0.5f), w}), w})});
	for (size_t i = 0; i < inputs.size(); ++i)
	{
		std::vector<uint32_t> parts;
		for (uint32_t c = 0; c < inputs[i].components; ++c)
		{
			const uint32_t key = inputs[i].location * 4 + c;
			float base = -0.4f + unit(mixSeed(key, 1)) * 0.5f;
			float slopeX = 0.3f + unit(mixSeed(key, 2)) * 0.6f;
			float slopeY = 0.2f + unit(mixSeed(key, 3)) * 0.5f;
			if (seed == Seed::Edge)
			{
				base = -3.0f + unit(mixSeed(key, 1));
				slopeX = 2.0f + unit(mixSeed(key, 2)) * 2.0f;
				slopeY = -1.0f + unit(mixSeed(key, 3)) * 3.0f;
			}
			else if (seed == Seed::Bright)
			{
				base = 1.0f + unit(mixSeed(key, 1));
				slopeX = 0.5f + unit(mixSeed(key, 2)) * 0.5f;
				slopeY = 0.5f + unit(mixSeed(key, 3)) * 0.5f;
			}
			else if (seed == Seed::Gentle)
			{
				base = 0.05f + unit(mixSeed(key, 1)) * 0.2f;
				slopeX = 0.1f + unit(mixSeed(key, 2)) * 0.15f;
				slopeY = 0.1f + unit(mixSeed(key, 3)) * 0.15f;
			}
			const Spv::Id value = module.op(Spv::Op::FAdd, f32,
				{module.op(Spv::Op::FAdd, f32,
					{module.constantFloat(base), module.op(Spv::Op::FMul, f32, {cornerX, module.constantFloat(slopeX)})}),
					module.op(Spv::Op::FMul, f32, {cornerY, module.constantFloat(slopeY)})});
			parts.push_back(value);
		}
		const Spv::Id value = parts.size() == 1 ? parts[0] : module.op(Spv::Op::CompositeConstruct, vectorOf(module, inputs[i].components), parts);
		module.opVoid(Spv::Op::Store, {outputs[i], value});
	}
	module.opVoid(Spv::Op::Return);
	module.endFunction();
	module.entryPoint(Spv::ExecutionModel::Vertex, main, "main", interface);
	return module.words();
}

std::vector<uint32_t> capturePixel(const StageVariable &input)
{
	Spv::Module module;
	module.capability(Spv::Capability::Shader);
	const Spv::Id f32 = module.typeFloat();
	const Spv::Id type = vectorOf(module, input.components);
	const Spv::Id source = module.globalVariable(module.typePointer(Spv::StorageClass::Input, type), Spv::StorageClass::Input);
	flatCapture(module, source, input);
	std::vector<Spv::Id> interface{source};
	std::vector<Spv::Id> outputs;
	for (uint32_t i = 0; i < targetCount; ++i)
	{
		const Spv::Id id = module.globalVariable(module.typePointer(Spv::StorageClass::Output, f32), Spv::StorageClass::Output);
		module.decorate(id, Spv::Decoration::Location, {i});
		outputs.push_back(id);
		interface.push_back(id);
	}
	const Spv::Id voidType = module.typeVoid();
	const Spv::Id main = module.beginFunction(voidType, module.typeFunction(voidType, {}));
	module.label();
	const Spv::Id value = module.op(Spv::Op::Load, type, {source});
	for (uint32_t i = 0; i < targetCount; ++i)
	{
		Spv::Id part = module.constantFloat(0.0f);
		if (input.components == 1 && i == 0)
			part = value;
		else if (input.components > 1 && i < input.components)
			part = module.op(Spv::Op::CompositeExtract, f32, {value, i});
		module.opVoid(Spv::Op::Store, {outputs[i], part});
	}
	module.opVoid(Spv::Op::Return);
	module.endFunction();
	module.entryPoint(Spv::ExecutionModel::Fragment, main, "main", interface);
	module.executionMode(main, Spv::ExecutionMode::OriginUpperLeft);
	return module.words();
}

bool validPatch(const std::vector<uint32_t> &words, const char *what, std::string &error)
{
	spvtools::SpirvTools tools(SPV_ENV_VULKAN_1_0);
	std::string message;
	tools.SetMessageConsumer([&](spv_message_level_t, const char *, const spv_position_t &, const char *text) {
		if (message.empty())
			message = text;
	});
	if (tools.Validate(words))
		return true;
	error = std::string(what) + " is not valid SPIR-V: " + message;
	return false;
}

std::string hex(uint32_t bits)
{
	char buffer[48];
	float value;
	std::memcpy(&value, &bits, sizeof(value));
	std::snprintf(buffer, sizeof(buffer), "%08x(%.9g)", bits, static_cast<double>(value));
	return buffer;
}

bool sameBits(uint32_t a, uint32_t b)
{
	const auto isNan = [](uint32_t bits) { return (bits & 0x7f800000u) == 0x7f800000u && (bits & 0x007fffffu); };
	return a == b || (isNan(a) && isNan(b));
}

std::optional<std::string> firstDifference(const std::vector<uint32_t> &own, const std::vector<uint32_t> &reference,
	unsigned &changed)
{
	std::optional<std::string> first;
	changed = 0;
	for (uint32_t pixel = 0; pixel < pixelCount; ++pixel)
	{
		bool differs = false;
		for (uint32_t target = 0; target < targetCount; ++target)
		{
			const uint32_t at = target * pixelCount + pixel;
			if (sameBits(own[at], reference[at]))
				continue;
			differs = true;
			if (!first)
				first = "pixel " + std::to_string(pixel % probeGridWidth) + "," + std::to_string(pixel / probeGridWidth) +
					" component " + std::to_string(target) + " own " + hex(own[at]) + " glslang " + hex(reference[at]);
		}
		changed += differs;
	}
	return first;
}

}

const char *seedName(Seed seed)
{
	switch (seed)
	{
		case Seed::Plain: return "plain";
		case Seed::Edge: return "edge";
		case Seed::Gentle: return "gentle";
		case Seed::Bright: return "bright";
	}
	return "unknown";
}

const char *fixedStateName(FixedState state)
{
	switch (state)
	{
		case FixedState::Seeded: return "seeded";
		case FixedState::AlphaNever: return "alpha never";
		case FixedState::AlphaLess: return "alpha less 128";
		case FixedState::AlphaEqual: return "alpha equal 0";
		case FixedState::AlphaNotEqual: return "alpha not equal 255";
		case FixedState::AlphaAlways: return "alpha always";
		case FixedState::FogFlat: return "fog linear start equals end";
	}
	return "unknown";
}

bool WriterDraw::open(std::string &error)
{
	m_device = Render::Create_Offscreen_Device(Render::Backend::Metal, &error);
	return m_device != nullptr;
}

Render::ShaderId WriterDraw::shader(const std::vector<uint32_t> &words, Render::ShaderStage stage,
	const RetailShader::Interface *interface, std::string &error)
{
	const auto key = std::make_pair(words, stage == Render::ShaderStage::Pixel);
	if (const auto found = m_shaders.find(key); found != m_shaders.end())
		return found->second;
	Render::ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words.data();
	desc.spirvWords = words.size();
	if (interface)
	{
		desc.floatRegisters = interface->floatConstantsUsed;
		desc.intRegisters = interface->intConstantsUsed;
		desc.boolRegisters = interface->boolConstantsUsed;
		desc.textureSlotMask = RetailShader::textureSlotMask(*interface);
	}
	desc.label = "writer probe";
	const Render::ShaderId id = m_device->Create_Shader(desc, &error);
	if (id)
		m_shaders.emplace(key, id);
	return id;
}

void WriterDraw::bindTextures(const RetailShader::Interface &stage, Seed seed)
{
	if (!m_samplers.count(seed))
	{
		Render::SamplerDesc desc;
		desc.addressU = desc.addressV = desc.addressW = seed == Seed::Plain ? Render::AddressMode::Wrap : Render::AddressMode::Clamp;
		desc.minFilter = desc.magFilter = seed == Seed::Plain ? Render::Filter::Linear : Render::Filter::Nearest;
		desc.mipFilter = Render::MipFilter::None;
		m_samplers[seed] = m_device->Create_Sampler(desc);
	}
	for (const auto &use : stage.textures)
	{
		if (use.vertexStage == stage.pixel)
			continue;
		const auto key = std::make_pair(use.kind, seed);
		if (!m_textures.count(key))
		{
			Render::TextureDesc desc;
			desc.format = Render::PixelFormat::RGBA8;
			desc.width = desc.height = 8;
			desc.kind = use.kind == RetailShader::TextureKind::Cube ? Render::TextureKind::Cube :
				use.kind == RetailShader::TextureKind::Volume ? Render::TextureKind::Volume : Render::TextureKind::Texture2D;
			if (use.kind == RetailShader::TextureKind::Volume)
				desc.width = desc.height = desc.depth = 4;
			const Render::TextureId texture = m_device->Create_Texture(desc);
			const uint32_t slices = use.kind == RetailShader::TextureKind::Cube ? 6 : 1;
			for (uint32_t slice = 0; slice < slices; ++slice)
			{
				std::vector<uint8_t> texels(desc.width * desc.height * desc.depth * 4);
				for (size_t i = 0; i < texels.size(); ++i)
					texels[i] = static_cast<uint8_t>(mixSeed(static_cast<uint32_t>(i) + slice * 4096,
						static_cast<uint32_t>(use.kind) * 16 + static_cast<uint32_t>(seed)) >> 24);
				Render::TextureRegion region;
				region.slice = slice;
				region.width = desc.width;
				region.height = desc.height;
				region.depth = desc.depth;
				m_device->Upload_Texture(texture, region, texels.data(), desc.width * 4, desc.width * desc.height * 4);
			}
			m_textures[key] = texture;
		}
		const Render::TextureBinding binding{m_textures[key], m_samplers[seed]};
		m_device->Set_Textures(stage.pixel ? Render::ShaderStage::Pixel : Render::ShaderStage::Vertex, use.slot, &binding, 1);
	}
}

bool WriterDraw::draw(Render::ShaderId vertex, Render::ShaderId pixel, const RetailShader::Interface &stage,
	const std::vector<uint32_t> &vertexInputs, Render::Topology topology, uint32_t vertexCount, Seed seed, Probe &out,
	std::string &error, FixedState fixedState)
{
	Render::PipelineDesc desc;
	desc.vertexShader = vertex;
	desc.pixelShader = pixel;
	Render::VertexLayoutDesc layout;
	for (size_t i = 0; i < vertexInputs.size() && i < Render::MaxVertexAttributes; ++i)
		layout.attributes[i] = {vertexInputs[i], 0, static_cast<uint32_t>(i * 16), Render::AttributeFormat::Float4};
	layout.attributeCount = static_cast<uint32_t>(std::min<size_t>(vertexInputs.size(), Render::MaxVertexAttributes));
	layout.streams[0].stride = std::max<uint32_t>(layout.attributeCount, 1) * 16;
	layout.streamCount = vertexInputs.empty() ? 0 : 1;
	desc.vertexLayout = m_device->Create_Vertex_Layout(layout);
	desc.raster.cull = Render::CullMode::None;
	desc.depthStencil.depthTest = false;
	desc.depthStencil.depthWrite = false;
	desc.targets.colorCount = targetCount;
	for (uint32_t i = 0; i < targetCount; ++i)
		desc.targets.color[i] = Render::PixelFormat::R32Float;
	desc.topology = topology;
	desc.label = "writer probe";
	const Render::PipelineId pipeline = m_device->Create_Pipeline(desc, &error);
	if (!pipeline)
		return false;

	std::vector<Render::TextureId> targets;
	for (uint32_t i = 0; i < targetCount; ++i)
	{
		Render::TextureDesc target;
		target.format = Render::PixelFormat::R32Float;
		target.width = probeGridWidth;
		target.height = probeGridHeight;
		target.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::CopySource;
		targets.push_back(m_device->Create_Texture(target));
	}
	const auto uniforms = uniformBytes(stage, seed, fixedState);
	Render::BufferDesc uniformDesc;
	uniformDesc.usage = Render::BufferUsage::Uniform;
	uniformDesc.bytes = static_cast<uint32_t>(uniforms.size());
	uniformDesc.initialData = uniforms.data();
	const Render::BufferId uniformBuffer = m_device->Create_Buffer(uniformDesc);
	std::vector<float> vertexData(std::max<size_t>(vertexInputs.size(), 1) * 4 * vertexCount);
	for (uint32_t v = 0; v < vertexCount; ++v)
		for (size_t i = 0; i < vertexInputs.size(); ++i)
			for (uint32_t c = 0; c < 4; ++c)
			{
				const uint32_t point = v / 3;
				const uint32_t hash = mixSeed(point * 64 + vertexInputs[i], c + 4 * static_cast<uint32_t>(seed));
				float value = unit(hash) * 3.0f - 1.5f;
				if (seed == Seed::Edge && (point + c) % 5 == 0)
					value = edgeValue(hash);
				else if (seed == Seed::Gentle)
					value = 0.05f + unit(hash) * 0.9f;
				else if (seed == Seed::Bright)
					value = 1.0f + unit(hash) * 2.0f;
				vertexData[(v * vertexInputs.size() + i) * 4 + c] = value;
			}
	Render::BufferDesc vertexDesc;
	vertexDesc.bytes = static_cast<uint32_t>(vertexData.size() * sizeof(float));
	vertexDesc.initialData = vertexData.data();
	const Render::BufferId vertexBuffer = m_device->Create_Buffer(vertexDesc);

	m_device->Begin_Frame();
	Render::PassDesc pass;
	pass.colorCount = targetCount;
	for (uint32_t i = 0; i < targetCount; ++i)
	{
		pass.color[i].texture = targets[i];
		pass.color[i].load = Render::LoadAction::Clear;
		pass.color[i].clearColor[0] = clearValue;
	}
	m_device->Begin_Pass(pass);
	m_device->Set_Pipeline(pipeline);
	m_device->Set_Viewport({0.0f, 0.0f, float(probeGridWidth), float(probeGridHeight), 0.0f, 1.0f});
	m_device->Set_Uniforms(stage.pixel ? Render::ShaderStage::Pixel : Render::ShaderStage::Vertex,
		{uniformBuffer, 0, uniformDesc.bytes});
	m_device->Set_Uniforms(stage.pixel ? Render::ShaderStage::Vertex : Render::ShaderStage::Pixel,
		{uniformBuffer, 0, uniformDesc.bytes});
	if (!vertexInputs.empty())
	{
		const Render::VertexBufferBinding binding{vertexBuffer, 0};
		m_device->Set_Vertex_Buffers(0, &binding, 1);
	}
	bindTextures(stage, seed);
	Render::DrawArguments arguments;
	arguments.vertexCount = vertexCount;
	m_device->Draw(arguments);
	m_device->End_Pass();
	std::vector<Render::ReadbackId> readbacks;
	Render::TextureRegion region;
	region.width = probeGridWidth;
	region.height = probeGridHeight;
	for (const auto target : targets)
		readbacks.push_back(m_device->Read_Texture(target, region));
	m_device->End_Frame();
	out.assign(targetCount * pixelCount, 0);
	bool ok = true;
	for (uint32_t i = 0; i < targetCount; ++i)
	{
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		while (!m_device->Readback_Ready(readbacks[i]) && std::chrono::steady_clock::now() < end)
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		ok &= m_device->Take_Readback(readbacks[i], out.data() + i * pixelCount, probeGridWidth * 4);
	}
	for (const auto target : targets)
		m_device->Release_Texture(target);
	m_device->Release_Buffer(uniformBuffer);
	m_device->Release_Buffer(vertexBuffer);
	if (!ok)
		error = "readback failed";
	return ok;
}

bool WriterDraw::compare(const RetailShader::Translation &reference, const std::vector<uint32_t> &candidate,
	DrawResult &result, std::string &error)
{
	return reference.shaderInterface.pixel ? comparePixel(reference, candidate, result, error) :
		compareVertex(reference, candidate, result, error);
}

bool WriterDraw::comparePixel(const RetailShader::Translation &reference, const std::vector<uint32_t> &candidate,
	DrawResult &result, std::string &error)
{
	const auto stage = stageInterface(reference.spirv, error);
	if (!stage)
		return false;
	std::vector<uint32_t> probes;
	for (const auto &output : stage->outputs)
		probes.push_back(output.location);
	if (reference.shaderInterface.writesDepth)
		probes.push_back(probeDepthOutput);
	for (const auto output : probes)
	{
		auto own = candidate;
		auto glslang = reference.spirv;
		if (!probePixel(own, output, error) || !probePixel(glslang, output, error) ||
			!validPatch(own, "own pixel probe", error) || !validPatch(glslang, "glslang pixel probe", error))
			return false;
		const std::string probe = output == probeDepthOutput ? "depth" : "oC" + std::to_string(output);
		const Render::ShaderId ownId = shader(own, Render::ShaderStage::Pixel, &reference.shaderInterface, error);
		const Render::ShaderId referenceId = shader(glslang, Render::ShaderStage::Pixel, &reference.shaderInterface, error);
		if (!ownId || !referenceId)
			return false;
		std::vector<std::pair<Seed, FixedState>> runs;
		for (const Seed seed : {Seed::Plain, Seed::Edge, Seed::Gentle, Seed::Bright})
			runs.emplace_back(seed, FixedState::Seeded);
		for (const FixedState state : {FixedState::AlphaNever, FixedState::AlphaLess, FixedState::AlphaEqual,
				FixedState::AlphaNotEqual, FixedState::AlphaAlways, FixedState::FogFlat})
			runs.emplace_back(Seed::Plain, state);
		for (const auto &[seed, state] : runs)
		{
			const Render::ShaderId feeder = shader(feederVertex(stage->inputs, seed), Render::ShaderStage::Vertex, nullptr, error);
			if (!feeder)
				return false;
			Probe ownPixels, referencePixels;
			if (!draw(feeder, ownId, reference.shaderInterface, {}, Render::Topology::TriangleList, 3, seed, ownPixels, error, state) ||
				!draw(feeder, referenceId, reference.shaderInterface, {}, Render::Topology::TriangleList, 3, seed, referencePixels, error,
					state))
				return false;
			result.draws += 2;
			for (uint32_t i = 0; i < pixelCount; ++i)
				result.keptPixels += !sameBits(referencePixels[i], std::bit_cast<uint32_t>(clearValue));
			unsigned changed = 0;
			if (const auto difference = firstDifference(ownPixels, referencePixels, changed))
			{
				result.changedPixels = changed;
				const std::string run = state == FixedState::Seeded ? seedName(seed) : fixedStateName(state);
				result.difference = DrawDifference{probe + " " + run, *difference};
				return true;
			}
		}
	}
	return true;
}

bool WriterDraw::compareVertex(const RetailShader::Translation &reference, const std::vector<uint32_t> &candidate,
	DrawResult &result, std::string &error)
{
	auto own = candidate;
	auto glslang = reference.spirv;
	VertexProbe ownProbe, referenceProbe;
	const float shiftX = 2.0f * Render::ViewportPixelCenterShift / probeGridWidth;
	const float shiftY = (Render::ClipSpaceYUp ? -2.0f : 2.0f) * Render::ViewportPixelCenterShift / probeGridHeight;
	if (!probeVertex(own, ownProbe, shiftX, shiftY, error) || !probeVertex(glslang, referenceProbe, shiftX, shiftY, error) ||
		!validPatch(own, "own vertex probe", error) || !validPatch(glslang, "glslang vertex probe", error))
		return false;
	const auto stage = stageInterface(glslang, error);
	if (!stage)
		return false;
	std::vector<uint32_t> inputs;
	for (const auto &input : stage->inputs)
		inputs.push_back(input.location);
	const Render::ShaderId ownId = shader(own, Render::ShaderStage::Vertex, &reference.shaderInterface, error);
	const Render::ShaderId referenceId = shader(glslang, Render::ShaderStage::Vertex, &reference.shaderInterface, error);
	if (!ownId || !referenceId)
		return false;
	for (const auto &output : stage->outputs)
	{
		const Render::ShaderId capture = shader(capturePixel(output), Render::ShaderStage::Pixel, nullptr, error);
		if (!capture)
			return false;
		for (const Seed seed : {Seed::Plain, Seed::Edge, Seed::Gentle, Seed::Bright})
		{
			Probe ownPixels, referencePixels;
			if (!draw(ownId, capture, reference.shaderInterface, inputs, Render::Topology::TriangleList, pixelCount * 3, seed, ownPixels,
					error) ||
				!draw(referenceId, capture, reference.shaderInterface, inputs, Render::Topology::TriangleList, pixelCount * 3, seed,
					referencePixels, error))
				return false;
			result.draws += 2;
			result.keptPixels += pixelCount;
			unsigned changed = 0;
			if (const auto difference = firstDifference(ownPixels, referencePixels, changed))
			{
				result.changedPixels = changed;
				result.difference = DrawDifference{"location " + std::to_string(output.location) + " " + seedName(seed), *difference};
				return true;
			}
			for (uint32_t i = 0; i < pixelCount; ++i)
				if (sameBits(referencePixels[i], std::bit_cast<uint32_t>(clearValue)))
				{
				{
					unsigned drawnPixels = 0;
					for (uint32_t j = 0; j < targetCount * pixelCount; ++j)
						drawnPixels += !sameBits(referencePixels[j], std::bit_cast<uint32_t>(clearValue));
					error = "probe point " + std::to_string(i) + " was not drawn, location " + std::to_string(output.location) +
						", " + std::to_string(drawnPixels) + " values written, first " + hex(referencePixels[0]);
				}
					return false;
				}
		}
	}
	return true;
}

}
