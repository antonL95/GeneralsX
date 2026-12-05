#include "RetailPcaWaterPass.h"

#include "RetailShader/Spirv.h"
#include "WW3D2/RenderEffectLayouts.h"

#include <algorithm>
#include <cstring>
#include <limits>

namespace RetailFX
{
namespace
{
constexpr auto textureSlots = RetailShader::textureSlotCount;
constexpr auto vertexFormat = Render::EffectVertexFormat::PcaWater;
static_assert(sizeof(WaterVertex) == Render::Effect_Format(vertexFormat).stride);

Render::ShaderId Build_Shader(Render::Device &device, RetailShader::Translation &source, std::string &error)
{
	const auto &shaderInterface = source.shaderInterface;
	if (!RetailShader::finishWithSpirv(source, shaderInterface.pixel, error))
		return {};
	Render::ShaderDesc desc;
	desc.stage = shaderInterface.pixel ? Render::ShaderStage::Pixel : Render::ShaderStage::Vertex;
	desc.spirv = source.spirv.data();
	desc.spirvWords = source.spirv.size();
	desc.floatRegisters = shaderInterface.floatConstantsUsed;
	desc.intRegisters = shaderInterface.intConstantsUsed;
	desc.boolRegisters = shaderInterface.boolConstantsUsed;
	desc.textureSlotMask = RetailShader::textureSlotMask(shaderInterface);
	desc.label = shaderInterface.pixel ? "PCA water pixel" : "PCA water vertex";
	return device.Create_Shader(desc, &error);
}
}

RetailPcaWaterPass::RetailPcaWaterPass(Render::Device &device) : m_device(device) {}

bool Bind_Pca_Water_Textures(PcaWaterSurface &surface, const RetailShader::PassRecord &state,
	Render::TextureId reflection, const FindPcaWaterTexture &findTexture)
{
	surface.textures.clear();
	std::vector<PcaWaterTextureSource> textures;
	bool hasReflection = false;
	for (const auto &[slot, sampler] : state.samplers)
	{
		const bool isReflection = sampler.texture == "WaterReflectionTexture";
		const auto texture = isReflection ? std::optional(PcaWaterTexture{reflection, Render::TextureKind::Texture2D})
			: findTexture ? findTexture(sampler.texture) : std::nullopt;
		if (!texture || !texture->id)
			return false;
		textures.push_back({slot, texture->kind, [id = texture->id] { return id; }});
		hasReflection |= isReflection;
	}
	if (!hasReflection)
		return false;
	surface.textures = std::move(textures);
	return true;
}

RetailPcaWaterPass::~RetailPcaWaterPass()
{
	if (m_vertex.shader)
		m_device.Release_Shader(m_vertex.shader);
	if (m_pixel.shader)
		m_device.Release_Shader(m_pixel.shader);
}

bool RetailPcaWaterPass::Setup(const Program &vertex, const Program &pixel, const RetailShader::PassRecord &state,
	const PcaWaterSurface &surface, const Render::TargetFormats &targets, bool additive, std::string &error)
{
	error.clear();
	if (m_pipeline)
	{
		error = "PCA water pass already initialized";
		return false;
	}

	RetailPass::BoundStages bound;
	for (const auto &texture : surface.textures)
	{
		if (texture.slot >= textureSlots || bound.kinds[texture.slot] || !texture.bind)
		{
			error = "Invalid or duplicate PCA water texture slot";
			return false;
		}
		bound.kinds[texture.slot] = texture.kind;
	}

	const auto options = RetailPass::optionsFor(state.state, bound, false);
	auto vs = RetailShader::translate(vertex.tokens, options, error);
	if (!vs)
		return false;
	auto ps = RetailShader::translate(pixel.tokens, options, error);
	if (!ps)
		return false;
	if (vs->shaderInterface.pixel || !ps->shaderInterface.pixel || vs->shaderInterface.major != 3 || ps->shaderInterface.major != 3 ||
		RetailShader::textureSlotMask(vs->shaderInterface))
	{
		error = "Expected PCA water shader model 3 stages with pixel samplers";
		return false;
	}

	std::vector<Render::ShaderInput> inputs;
	for (const auto &input : vs->shaderInterface.inputs)
	{
		Render::VertexUsage usage;
		if (!Render::Usage_From_D3D(input.usage, usage))
		{
			error = "Unrecognized PCA water vertex input";
			return false;
		}
		inputs.push_back({input.location, usage, input.usageIndex});
	}
	Render::VertexLayoutDesc layout;
	if (!Render::Effect_Layout(Render::Effect_Elements(vertexFormat), inputs, layout))
	{
		error = "PCA water vertex layout does not match the shader";
		return false;
	}

	const auto pixelSlots = RetailShader::textureSlotMask(ps->shaderInterface);
	std::array<Render::SamplerId, textureSlots> samplers{};
	for (unsigned slot = 0; slot < textureSlots; ++slot)
	{
		if (!(pixelSlots & (1u << slot)))
			continue;
		if (!bound.kinds[slot])
		{
			error = "Missing source for a PCA water sampler";
			return false;
		}
		const auto found = std::find_if(state.samplers.begin(), state.samplers.end(),
			[slot](const auto &sampler) { return sampler.first == slot; });
		const auto desc = found == state.samplers.end() ? Render::SamplerDesc{} : RetailPass::samplerFor(found->second);
		samplers[slot] = m_device.Create_Sampler(desc);
		if (!samplers[slot])
		{
			error = "PCA water sampler creation failed";
			return false;
		}
	}

	if (m_vertex.shader)
		m_device.Release_Shader(m_vertex.shader);
	if (m_pixel.shader)
		m_device.Release_Shader(m_pixel.shader);
	m_vertex.shader = Build_Shader(m_device, *vs, error);
	if (!m_vertex.shader)
	{
		m_pixel.shader = {};
		return false;
	}
	m_pixel.shader = Build_Shader(m_device, *ps, error);
	if (!m_pixel.shader)
		return false;

	Render::PipelineDesc base;
	base.vertexShader = m_vertex.shader;
	base.pixelShader = m_pixel.shader;
	base.vertexLayout = m_device.Create_Vertex_Layout(layout);
	base.targets = targets;
	base.label = "PCA water";
	auto pipeline = RetailPass::pipelineFor(state.state, base);
	pipeline.raster.cull = Render::CullMode::None;
	if (additive)
	{
		pipeline.blend[0].destinationColor = Render::BlendFactor::One;
		if (!state.state.separateAlpha.value_or(false))
			pipeline.blend[0].destinationAlpha = Render::BlendFactor::One;
	}
	m_pipeline = m_device.Create_Pipeline(pipeline, &error);
	if (!m_pipeline)
		return false;

	m_vertex.program = vertex;
	m_vertex.layout = RetailShader::uniformLayout(vs->shaderInterface);
	m_pixel.program = pixel;
	m_pixel.layout = RetailShader::uniformLayout(ps->shaderInterface);
	m_samplers = samplers;
	m_bound = bound;
	m_dynamic = RetailPass::dynamicFor(state.state);
	RetailPass::fixedUniformsFor(state.state, m_fixed);
	return true;
}

void RetailPcaWaterPass::Load_Uniforms(const Stage &stage, Render::ShaderStage shaderStage, const Registers &registers,
	const Render::TransientAllocation &allocation) const
{
	RetailShader::Constants constants;
	static_assert(sizeof(constants.c) == sizeof(registers.floats));
	std::memcpy(constants.c, registers.floats.data(), sizeof(constants.c));
	for (unsigned index = 0; index < stage.layout.boolRegisters; ++index)
		constants.setBool(index, registers.booleans[index] != 0);
	constants.fixed = m_fixed;
	const auto bytes = constants.pack(stage.layout);
	std::memcpy(allocation.cpu, bytes.data(), bytes.size());
	m_device.Set_Uniforms(shaderStage, {allocation.buffer, allocation.offset, stage.layout.bytes()});
}

bool RetailPcaWaterPass::Draw(const PcaWaterSurface &surface, const SetBinding &setBinding)
{
	if (!m_pipeline || !setBinding || surface.vertices.empty() || surface.indices.empty() || surface.indices.size() % 3 ||
		surface.vertices.size() > std::numeric_limits<std::uint16_t>::max() + 1u ||
		surface.indices.size() > std::numeric_limits<std::uint32_t>::max() / sizeof(std::uint16_t) ||
		*std::max_element(surface.indices.begin(), surface.indices.end()) >= surface.vertices.size())
		return false;

	std::array<Render::TextureBinding, textureSlots> bindings{};
	for (const auto &source : surface.textures)
	{
		if (source.slot >= textureSlots || !source.bind || source.kind != m_bound.kinds[source.slot])
			return false;
		if (m_samplers[source.slot])
			bindings[source.slot] = {source.bind(), m_samplers[source.slot]};
	}
	for (unsigned slot = 0; slot < textureSlots; ++slot)
		if (m_samplers[slot] && !bindings[slot].texture)
			return false;

	Registers vertexRegisters;
	Registers pixelRegisters;
	if (!fillRegisters(m_vertex.program, setBinding, vertexRegisters) || !fillRegisters(m_pixel.program, setBinding, pixelRegisters))
		return false;

	const auto vertexBytes = static_cast<std::uint32_t>(surface.vertices.size() * sizeof(WaterVertex));
	const auto indexBytes = static_cast<std::uint32_t>(surface.indices.size() * sizeof(std::uint16_t));
	const auto vertices = m_device.Allocate_Transient(Render::BufferUsage::Vertex, vertexBytes);
	const auto indices = m_device.Allocate_Transient(Render::BufferUsage::Index, indexBytes);
	const auto vsUniforms = m_device.Allocate_Transient(Render::BufferUsage::Uniform, m_vertex.layout.bytes());
	const auto psUniforms = m_device.Allocate_Transient(Render::BufferUsage::Uniform, m_pixel.layout.bytes());
	if (!vertices || !indices || !vsUniforms || !psUniforms)
		return false;
	std::memcpy(vertices.cpu, surface.vertices.data(), vertexBytes);
	std::memcpy(indices.cpu, surface.indices.data(), indexBytes);

	m_device.Set_Pipeline(m_pipeline);
	if (m_dynamic.depthBias)
		m_device.Set_Depth_Bias(*m_dynamic.depthBias);
	if (m_dynamic.stencilReference)
		m_device.Set_Stencil_Reference(*m_dynamic.stencilReference);
	if (m_dynamic.blendConstant)
		m_device.Set_Blend_Constant(m_dynamic.blendConstant->data());
	const Render::VertexBufferBinding vertexBuffer{vertices.buffer, vertices.offset};
	m_device.Set_Vertex_Buffers(0, &vertexBuffer, 1);
	m_device.Set_Index_Buffer(indices.buffer, indices.offset, Render::IndexFormat::UInt16);
	Load_Uniforms(m_vertex, Render::ShaderStage::Vertex, vertexRegisters, vsUniforms);
	Load_Uniforms(m_pixel, Render::ShaderStage::Pixel, pixelRegisters, psUniforms);
	if (!m_device.Set_Textures(Render::ShaderStage::Pixel, 0, bindings.data(), bindings.size()))
		return false;
	m_device.Draw_Indexed({static_cast<std::uint32_t>(surface.indices.size())});
	return true;
}

}
