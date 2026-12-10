#include "W3DDevice/GameClient/W3DLayerPost.h"

#include "RetailShader/EffectState.h"
#include "RetailShader/HandWritten.h"
#include "RetailShader/Translator.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/RetailPass.h"
#include "WW3D2/retailfx.h"
#include "WW3D2/retailfxprogram.h"
#include "WW3D2/retailfxstate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace
{

const char *const TargetLabels[] = {
	"post composite",
	"post composite 1",
	"post bloom 0",
	"post bloom 1",
	"post glow 0",
	"post glow 1",
	"post glow depth"
};

const char *const PixelShaderNames[] = {
	"PostCopy",
	"BloomExtract",
	"BloomBlur4Tap",
	"BloomComposite",
	"BloomCompositeHdr",
	"ToneMapOnly",
	"PostFxaa",
	"GlowBlur4Tap"
};

const char *const PipelineLabels[] = {
	"post copy",
	"post bloom extract",
	"post bloom blur",
	"post bloom composite",
	"post bloom composite hdr",
	"post tone map",
	"post fxaa",
	"post glow blur"
};

struct LookupVertex
{
	float x;
	float y;
	float u;
	float v;
};

}

W3DLayerPost::W3DLayerPost(Render::Device &device) : Layer(device) {}

std::vector<W3DLayerGlowTap> Build_Retail_Glow_Kernel(const W3DLayerGlowConfig &config)
{
	std::vector<W3DLayerGlowTap> taps;
	const int diameter = config.diameter;
	if (diameter < 1 || diameter > config.textureWidth)
		return taps;

	const float scale = 15.0f / static_cast<float>(diameter);
	const float amplitudeScale = scale > 1.0f ? (1.0f + scale) * 0.5f : scale;
	const float half = static_cast<float>(diameter - 1) * 0.5f;
	for (int i = 0; i < diameter; ++i)
	{
		const float offset = static_cast<float>(i) - half - 0.1f;
		const float distance = half > 0.0f ? offset / half : 0.0f;
		const float squared = distance * distance;
		const float weight = amplitudeScale *
			(config.amplitude1 / std::exp(squared * config.radiusScale1) +
			 config.amplitude2 / std::exp(squared * config.radiusScale2));
		if (weight > 0.01f)
			taps.push_back({offset, weight * config.intensity});
	}
	taps.resize((taps.size() + 3) / 4 * 4);
	return taps;
}

W3DLayerPost::~W3DLayerPost()
{
	if (LookupVolumeTexture)
	{
		Layer.Release_Texture(LookupVolumeTexture);
		LookupVolumeTexture = {};
	}
	Release_Targets();
	Release_Shaders();
	Release_Lookup();
}

Render::TextureId W3DLayerPost::Ensure_Lookup_Volume(std::uint64_t revision, const std::uint8_t *pixels, std::uint32_t size)
{
	if (pixels == nullptr || size == 0)
		return {};
	if (LookupVolumeTexture && LookupVolumeRevision == revision && LookupVolumeSize == size)
		return LookupVolumeTexture;
	if (LookupVolumeTexture && LookupVolumeSize != size)
	{
		Layer.Release_Texture(LookupVolumeTexture);
		LookupVolumeTexture = {};
	}
	if (!LookupVolumeTexture)
	{
		Render::TextureDesc desc;
		desc.kind = Render::TextureKind::Volume;
		desc.width = size;
		desc.height = size;
		desc.depth = size;
		desc.levels = 1;
		desc.format = Render::PixelFormat::BGRA8;
		desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopyDestination;
		desc.label = "post-lookup-volume";
		LookupVolumeTexture = Layer.Create_Texture(desc);
		if (!LookupVolumeTexture)
			return {};
		LookupVolumeSize = size;
	}
	Render::TextureRegion region;
	region.width = size;
	region.height = size;
	region.depth = size;
	Layer.Upload_Texture(LookupVolumeTexture, region, pixels, size * 4u, size * size * 4u);
	LookupVolumeRevision = revision;
	return LookupVolumeTexture;
}

const char *W3DLayerPost::Test_Flag_List()
{
	static const char *const flags = std::getenv("GENERALSX_TEST_POST_FLAGS");
	return flags;
}

bool W3DLayerPost::From_Old_Scene_Enabled()
{
	return false;
}

bool W3DLayerPost::Test_Flags(W3DLayerPostSettings &settings)
{
	const char *const flags = Test_Flag_List();
	if (flags == nullptr)
		return false;
	settings.bloom = std::strstr(flags, "bloom") != nullptr;
	settings.hdr = std::strstr(flags, "hdr") != nullptr;
	settings.fxaa = std::strstr(flags, "fxaa") != nullptr;
	return true;
}

int W3DLayerPost::Target_Width(Target target) const
{
	switch (target)
	{
	case Bloom0:
	case Bloom1:
		return std::max(1, Width / 4);
	case Glow0:
	case Glow1:
	case GlowDepth:
		return GlowSize;
	default:
		return Width;
	}
}

int W3DLayerPost::Target_Height(Target target) const
{
	switch (target)
	{
	case Bloom0:
	case Bloom1:
		return std::max(1, Height / 4);
	case Glow0:
	case Glow1:
	case GlowDepth:
		return GlowSize;
	default:
		return Height;
	}
}

std::uint64_t W3DLayerPost::Target_Bytes(Target target) const
{
	return static_cast<std::uint64_t>(Target_Width(target)) * static_cast<std::uint64_t>(Target_Height(target)) * 4u;
}

void W3DLayerPost::Ensure(Target target)
{
	if (Targets[target] || Target_Width(target) <= 0 || Target_Height(target) <= 0)
		return;
	Render::TextureDesc desc;
	desc.width = static_cast<std::uint32_t>(Target_Width(target));
	desc.height = static_cast<std::uint32_t>(Target_Height(target));
	desc.label = TargetLabels[target];
	if (target == GlowDepth)
	{
		desc.format = Layer.Caps().depth24Stencil8 ? Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
		desc.usage = Render::TextureUsage::DepthTarget;
	}
	else
	{
		desc.format = Render::PixelFormat::BGRA8;
		desc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled | Render::TextureUsage::CopySource;
	}
	Targets[target] = Layer.Create_Texture(desc);
}

void W3DLayerPost::Ensure_Targets(const W3DLayerPostSettings &settings, bool copyOnly)
{
	const bool hasLookup = settings.lookupBlend > 0.0f && static_cast<bool>(settings.lookupVolume) && Has_Lookup_Effect();
	const bool hasComposite = settings.bloom || settings.hdr;
	const bool hasFxaa = settings.fxaa;
	int fullPasses = (hasLookup ? 1 : 0) + (hasComposite ? 1 : 0) + (hasFxaa ? 1 : 0);
	if (fullPasses == 0 && (copyOnly || settings.copy))
		fullPasses = 1;
	if (fullPasses >= 1)
		Ensure(Composite);
	if (fullPasses >= 2)
		Ensure(Composite1);
	if (settings.bloom)
	{
		Ensure(Bloom0);
		Ensure(Bloom1);
	}
	if (settings.glow)
	{
		Ensure(Glow0);
		Ensure(Glow1);
		Ensure(GlowDepth);
	}
}

void W3DLayerPost::Release_Targets()
{
	for (Render::TextureId &target : Targets)
	{
		if (target)
			Layer.Release_Texture(target);
		target = {};
	}
}

void W3DLayerPost::Release_Shaders()
{
	for (Render::ShaderId &shader : PixelShaders)
	{
		if (shader)
			Layer.Release_Shader(shader);
		shader = {};
	}
	if (VertexShader)
		Layer.Release_Shader(VertexShader);
	VertexShader = {};
	for (Render::PipelineId &pipeline : Pipelines)
		pipeline = {};
	GlowBlurBlendPipeline = {};
	GlowCompositePipeline = {};
	PipelinesReady = false;
}

void W3DLayerPost::Release_Lookup()
{
	if (LookupVertexShader)
		Layer.Release_Shader(LookupVertexShader);
	if (LookupPixelShader)
		Layer.Release_Shader(LookupPixelShader);
	LookupVertexShader = {};
	LookupPixelShader = {};
	LookupPipeline = {};
	LookupLayout = {};
	LookupSceneSampler = {};
	LookupVolumeSampler = {};
	LookupVertexUniformBytes = 0;
	LookupPixelUniformBytes = 0;
	LookupPixelFixedOffset = 0;
	LookupPixelFloatRegisters = 0;
	LookupBlendRegister = 0;
	LookupSceneSlot = 0;
	LookupVolumeSlot = 1;
	LookupFixedState = {};
}

void W3DLayerPost::Set_Lookup_Effect_Loader(LookupEffectLoader loader)
{
	LookupLoader = std::move(loader);
	LookupLoadAttempted = false;
}

void W3DLayerPost::Ensure_Lookup_Effect_Loaded()
{
	if (!Has_Lookup_Effect() && !LookupLoadAttempted && LookupLoader)
	{
		LookupLoadAttempted = true;
		if (const auto effect = LookupLoader())
			Configure_Lookup_Effect(*effect);
	}
}

bool W3DLayerPost::Configure_Lookup_Effect(const RetailFX::Effect &effect, std::string *error)
{
	std::string localError;
	std::string *message = error ? error : &localError;
	Release_Lookup();

	const auto technique = std::find_if(effect.techniques.begin(), effect.techniques.end(),
		[](const RetailFX::Technique &item) { return item.name == "Default"; });
	if (technique == effect.techniques.end() || technique->passes.size() != 1)
	{
		*message = "lookup effect missing single-pass Default technique";
		return false;
	}

	const RetailFX::Pass &pass = technique->passes.front();
	const auto prepared = RetailFX::preparePass(pass, *message);
	if (!prepared)
		return false;

	const auto parameterDefault = [&](std::string_view parameter) -> std::optional<RetailFX::ParameterValue> {
		for (const auto &item : effect.parameters)
			if (item.value.name == parameter)
				return RetailFX::ParameterValue{RetailFX::stateValueType(item.value.type), item.value.words};
		return std::nullopt;
	};
	const auto record = RetailFX::evaluatePass(*prepared,
		[](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {}, parameterDefault, *message);
	if (!record)
		return false;

	const auto findProgram = [&](unsigned operation, bool vertex) -> std::optional<RetailFX::Program> {
		const auto state = std::find_if(pass.states.begin(), pass.states.end(),
			[operation](const RetailFX::State &item) { return item.operation == operation; });
		if (state == pass.states.end() || state->index != 0 ||
			state->resourceUsage != RetailFX::ResourceUsage::Program ||
			state->value.type != (vertex ? RetailFX::ValueType::VertexShader : RetailFX::ValueType::PixelShader))
			return std::nullopt;
		return RetailFX::readProgram(state->resource, vertex);
	};
	const auto vertexProgram = findProgram(146, true);
	const auto pixelProgram = findProgram(147, false);
	if (!vertexProgram || !pixelProgram || !vertexProgram->instructions.empty() || !pixelProgram->instructions.empty())
	{
		*message = "lookup effect missing readable shaders";
		return false;
	}

	const auto findBinding = [&](std::string_view name, unsigned bank, std::uint32_t &slot) -> bool {
		const auto found = std::find_if(pixelProgram->bindings.begin(), pixelProgram->bindings.end(),
			[name, bank](const RetailFX::Binding &binding) {
				return binding.name == name && binding.bank == bank && binding.count >= 1;
			});
		if (found == pixelProgram->bindings.end())
			return false;
		slot = found->first;
		return true;
	};
	std::uint32_t blendRegister = 0;
	std::uint32_t sceneSlot = 0;
	std::uint32_t volumeSlot = 1;
	if (!findBinding("BlendFactor", 2, blendRegister) ||
		!findBinding("FrameBufferSampler", 3, sceneSlot) ||
		!findBinding("LookupTableSampler", 3, volumeSlot) ||
		sceneSlot >= Render::MaxPixelTextures || volumeSlot >= Render::MaxPixelTextures || sceneSlot == volumeSlot)
	{
		*message = "lookup effect missing expected shader bindings";
		return false;
	}

	const auto makeSampler = [&](std::string_view name, RetailFX::ValueType expectedType, std::string_view expectedTexture,
		Render::SamplerId &outSampler) -> bool {
		const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
			[name](const RetailFX::Parameter &item) { return item.value.name == name; });
		if (param == effect.parameters.end() || param->value.type != expectedType)
		{
			*message = std::string("lookup effect missing sampler ") + std::string(name);
			return false;
		}
		const auto inputs = RetailFX::stateInputs(param->value.samplerStates, *message);
		if (!inputs)
			return false;
		std::vector<RetailShader::StateNote> notes;
		std::vector<RetailShader::DeferredState> deferred;
		const RetailShader::SamplerState state = RetailShader::decodeSampler(*inputs, notes, deferred);
		if (!deferred.empty() || state.texture != expectedTexture)
		{
			*message = std::string("lookup effect sampler invalid ") + std::string(name);
			return false;
		}
		Render::SamplerDesc base;
		base.mipFilter = Render::MipFilter::None;
		outSampler = Layer.Create_Sampler(RetailPass::samplerFor(state, base));
		if (!outSampler)
		{
			*message = std::string("failed to create lookup sampler ") + std::string(name);
			return false;
		}
		return true;
	};

	if (!makeSampler("FrameBufferSampler", RetailFX::ValueType::Sampler2D, "FrameBufferTexture", LookupSceneSampler) ||
		!makeSampler("LookupTableSampler", RetailFX::ValueType::Sampler3D, "LookupTexture", LookupVolumeSampler))
	{
		Release_Lookup();
		return false;
	}

	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto vertexTranslation = RetailShader::translate(vertexProgram->tokens, options, *message);
	if (!vertexTranslation || vertexTranslation->spirv.empty())
	{
		Release_Lookup();
		return false;
	}
	const auto pixelTranslation = RetailShader::translate(pixelProgram->tokens, options, *message);
	if (!pixelTranslation || pixelTranslation->spirv.empty())
	{
		Release_Lookup();
		return false;
	}
	const bool hasVolume = std::any_of(pixelTranslation->shaderInterface.textures.begin(),
		pixelTranslation->shaderInterface.textures.end(), [volumeSlot](const RetailShader::TextureUse &use) {
			return !use.vertexStage && use.slot == volumeSlot && use.kind == RetailShader::TextureKind::Volume;
		});
	if (!hasVolume)
	{
		*message = "lookup pixel shader does not declare 3D volume sampler";
		Release_Lookup();
		return false;
	}

	Render::VertexElements elements;
	elements.elements = {
		Render::Effect_Element(0, Render::AttributeFormat::Float2, Render::VertexUsage::Position, 0),
		Render::Effect_Element(8, Render::AttributeFormat::Float2, Render::VertexUsage::TexCoord, 0)
	};
	elements.stride = sizeof(LookupVertex);
	elements.valid = true;
	std::vector<Render::ShaderInput> shaderInputs;
	shaderInputs.reserve(vertexTranslation->shaderInterface.inputs.size());
	for (const RetailShader::VertexInput &input : vertexTranslation->shaderInterface.inputs)
	{
		Render::VertexUsage usage = Render::VertexUsage::Position;
		if (!Render::Usage_From_D3D(input.usage, usage))
		{
			*message = "unsupported lookup vertex input usage";
			Release_Lookup();
			return false;
		}
		shaderInputs.push_back({input.location, usage, input.usageIndex});
	}
	Render::VertexLayoutDesc layoutDesc;
	if (!Render::Effect_Layout(elements, shaderInputs, layoutDesc))
	{
		*message = "lookup vertex shader inputs do not match quad layout";
		Release_Lookup();
		return false;
	}
	LookupLayout = Layer.Create_Vertex_Layout(layoutDesc);
	if (!LookupLayout)
	{
		*message = "failed to create lookup vertex layout";
		Release_Lookup();
		return false;
	}

	Render::ShaderDesc vsDesc;
	vsDesc.stage = Render::ShaderStage::Vertex;
	vsDesc.spirv = vertexTranslation->spirv.data();
	vsDesc.spirvWords = vertexTranslation->spirv.size();
	vsDesc.entryPoint = vertexTranslation->entry.c_str();
	vsDesc.floatRegisters = vertexTranslation->shaderInterface.floatConstantsUsed;
	vsDesc.intRegisters = vertexTranslation->shaderInterface.intConstantsUsed;
	vsDesc.boolRegisters = vertexTranslation->shaderInterface.boolConstantsUsed;
	vsDesc.textureSlotMask = RetailShader::textureSlotMask(vertexTranslation->shaderInterface);
	vsDesc.sourceHash = RetailShader::glslTextHash(vertexTranslation->text);
	vsDesc.label = "post lookup vs";
	LookupVertexUniformBytes = Render::Uniform_Block_Bytes(vsDesc);
	LookupVertexShader = Layer.Create_Shader(vsDesc, message);
	if (!LookupVertexShader)
	{
		Release_Lookup();
		return false;
	}

	Render::ShaderDesc psDesc;
	psDesc.stage = Render::ShaderStage::Pixel;
	psDesc.spirv = pixelTranslation->spirv.data();
	psDesc.spirvWords = pixelTranslation->spirv.size();
	psDesc.entryPoint = pixelTranslation->entry.c_str();
	psDesc.floatRegisters = pixelTranslation->shaderInterface.floatConstantsUsed;
	psDesc.intRegisters = pixelTranslation->shaderInterface.intConstantsUsed;
	psDesc.boolRegisters = pixelTranslation->shaderInterface.boolConstantsUsed;
	psDesc.textureSlotMask = RetailShader::textureSlotMask(pixelTranslation->shaderInterface);
	psDesc.sourceHash = RetailShader::glslTextHash(pixelTranslation->text);
	psDesc.label = "post lookup ps";
	LookupPixelUniformBytes = Render::Uniform_Block_Bytes(psDesc);
	LookupPixelFixedOffset = Render::Uniform_Fixed_Offset(psDesc);
	LookupPixelFloatRegisters = psDesc.floatRegisters;
	LookupPixelShader = Layer.Create_Shader(psDesc, message);
	if (!LookupPixelShader)
	{
		Release_Lookup();
		return false;
	}

	Render::PipelineDesc base;
	base.vertexShader = LookupVertexShader;
	base.pixelShader = LookupPixelShader;
	base.vertexLayout = LookupLayout;
	base.topology = Render::Topology::TriangleStrip;
	base.raster.cull = Render::CullMode::None;
	base.depthStencil.depthTest = false;
	base.depthStencil.depthWrite = false;
	base.targets.colorCount = 1;
	base.targets.color[0] = Render::PixelFormat::BGRA8;
	base.label = "post color lookup";
	const Render::PipelineDesc pipelineDesc = RetailPass::pipelineFor(record->state, base);
	LookupPipeline = Layer.Create_Pipeline(pipelineDesc, message);
	if (!LookupPipeline)
	{
		Release_Lookup();
		return false;
	}

	RetailShader::FixedState fixed;
	RetailPass::fixedUniformsFor(record->state, fixed);
	std::memcpy(&LookupFixedState, &fixed, sizeof(LookupFixedState));
	LookupBlendRegister = blendRegister;
	LookupSceneSlot = sceneSlot;
	LookupVolumeSlot = volumeSlot;
	return true;
}

bool W3DLayerPost::Build_Pipelines(std::string *error)
{
	if (PipelinesReady)
		return true;

	if (!LinearClamp)
	{
		Render::SamplerDesc sampler;
		sampler.addressU = Render::AddressMode::Clamp;
		sampler.addressV = Render::AddressMode::Clamp;
		sampler.addressW = Render::AddressMode::Clamp;
		sampler.minFilter = Render::Filter::Linear;
		sampler.magFilter = Render::Filter::Linear;
		sampler.mipFilter = Render::MipFilter::None;
		LinearClamp = Layer.Create_Sampler(sampler);
	}
	if (!QuadLayout)
		QuadLayout = Layer.Create_Vertex_Layout(Render::VertexLayoutDesc{});

	const RetailShader::Translation vertex = RetailShader::postQuadVertex();
	Render::ShaderDesc vertexDesc;
	vertexDesc.stage = Render::ShaderStage::Vertex;
	vertexDesc.spirv = vertex.spirv.data();
	vertexDesc.spirvWords = vertex.spirv.size();
	vertexDesc.entryPoint = vertex.entry.c_str();
	vertexDesc.floatRegisters = vertex.shaderInterface.floatConstantsUsed;
	vertexDesc.intRegisters = vertex.shaderInterface.intConstantsUsed;
	vertexDesc.boolRegisters = vertex.shaderInterface.boolConstantsUsed;
	vertexDesc.textureSlotMask = 0;
	vertexDesc.sourceHash = RetailShader::glslTextHash(vertex.text);
	vertexDesc.label = "post quad vs";
	VertexUniformBytes = Render::Uniform_Block_Bytes(vertexDesc);

	std::string localError;
	std::string *message = error ? error : &localError;
	VertexShader = Layer.Create_Shader(vertexDesc, message);
	if (!VertexShader)
	{
		Release_Shaders();
		return false;
	}

	const auto shaders = RetailShader::handWrittenShaders();
	for (int index = 0; index < ShaderCount; ++index)
	{
		const std::string_view wanted = PixelShaderNames[index];
		const auto found = std::find_if(shaders.begin(), shaders.end(),
			[wanted](const RetailShader::NamedTranslation &entry) { return entry.name == wanted; });
		if (found == shaders.end())
		{
			*message = std::string("missing post shader ") + PixelShaderNames[index];
			Release_Shaders();
			return false;
		}
		const auto words = RetailShader::handWrittenSpirv(found->translation.text);
		if (!words || words->empty())
		{
			*message = std::string("missing SPIR-V for ") + PixelShaderNames[index];
			Release_Shaders();
			return false;
		}

		Render::ShaderDesc pixelDesc;
		pixelDesc.stage = Render::ShaderStage::Pixel;
		pixelDesc.spirv = words->data();
		pixelDesc.spirvWords = words->size();
		pixelDesc.entryPoint = found->translation.entry.c_str();
		pixelDesc.floatRegisters = found->translation.shaderInterface.floatConstantsUsed;
		pixelDesc.intRegisters = found->translation.shaderInterface.intConstantsUsed;
		pixelDesc.boolRegisters = found->translation.shaderInterface.boolConstantsUsed;
		pixelDesc.textureSlotMask = RetailShader::textureSlotMask(found->translation.shaderInterface);
		pixelDesc.sourceHash = RetailShader::glslTextHash(found->translation.text);
		pixelDesc.label = PipelineLabels[index];
		PixelUniformBytes[index] = Render::Uniform_Block_Bytes(pixelDesc);

		PixelShaders[index] = Layer.Create_Shader(pixelDesc, message);
		if (!PixelShaders[index])
		{
			Release_Shaders();
			return false;
		}

		Render::PipelineDesc pipelineDesc;
		pipelineDesc.vertexShader = VertexShader;
		pipelineDesc.pixelShader = PixelShaders[index];
		pipelineDesc.vertexLayout = QuadLayout;
		pipelineDesc.raster.cull = Render::CullMode::None;
		pipelineDesc.depthStencil.depthTest = false;
		pipelineDesc.depthStencil.depthWrite = false;
		pipelineDesc.targets.colorCount = 1;
		pipelineDesc.targets.color[0] = Render::PixelFormat::BGRA8;
		pipelineDesc.label = PipelineLabels[index];

		Pipelines[index] = Layer.Create_Pipeline(pipelineDesc, message);
		if (!Pipelines[index])
		{
			Release_Shaders();
			return false;
		}
	}

	const auto makeBlendPipeline = [&](PassShader shader, const char *label) -> Render::PipelineId {
		Render::PipelineDesc blendDesc;
		blendDesc.vertexShader = VertexShader;
		blendDesc.pixelShader = PixelShaders[shader];
		blendDesc.vertexLayout = QuadLayout;
		blendDesc.raster.cull = Render::CullMode::None;
		blendDesc.depthStencil.depthTest = false;
		blendDesc.depthStencil.depthWrite = false;
		blendDesc.blend[0].enabled = true;
		blendDesc.blend[0].sourceColor = Render::BlendFactor::One;
		blendDesc.blend[0].destinationColor = Render::BlendFactor::InverseSourceColor;
		blendDesc.blend[0].colorOperation = Render::BlendOperation::Add;
		blendDesc.blend[0].sourceAlpha = Render::BlendFactor::One;
		blendDesc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceColor;
		blendDesc.blend[0].alphaOperation = Render::BlendOperation::Add;
		blendDesc.targets.colorCount = 1;
		blendDesc.targets.color[0] = Render::PixelFormat::BGRA8;
		blendDesc.label = label;
		return Layer.Create_Pipeline(blendDesc, message);
	};

	GlowBlurBlendPipeline = makeBlendPipeline(ShaderGlowBlur4Tap, "post glow blur blend");
	GlowCompositePipeline = makeBlendPipeline(ShaderCopy, "post glow composite");
	if (!GlowBlurBlendPipeline || !GlowCompositePipeline)
	{
		Release_Shaders();
		return false;
	}

	PipelinesReady = true;
	return true;
}

bool W3DLayerPost::Draw_Lookup(Render::TextureId source, Render::TextureId volume, Render::TextureId destination,
	int width, int height, float blend)
{
	if (!LookupPipeline || !source || !volume || !destination || width <= 0 || height <= 0 || !std::isfinite(blend))
		return false;

	const float x = -1.0f / static_cast<float>(width);
	const float y = 1.0f / static_cast<float>(height);
	const LookupVertex quad[4] = {
		{-1.0f + x, 1.0f + y, 0.0f, 0.0f},
		{1.0f + x, 1.0f + y, 1.0f, 0.0f},
		{-1.0f + x, -1.0f + y, 0.0f, 1.0f},
		{1.0f + x, -1.0f + y, 1.0f, 1.0f}
	};
	const Render::TransientAllocation vertices = Layer.Allocate_Transient(Render::BufferUsage::Vertex, sizeof(quad));
	const Render::TransientAllocation vertexUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, LookupVertexUniformBytes);
	const Render::TransientAllocation pixelUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, LookupPixelUniformBytes);
	if (!vertices || !vertexUniforms || !pixelUniforms)
		return false;

	std::memcpy(vertices.cpu, quad, sizeof(quad));
	std::memset(vertexUniforms.cpu, 0, LookupVertexUniformBytes);
	std::memset(pixelUniforms.cpu, 0, LookupPixelUniformBytes);
	if (LookupBlendRegister < LookupPixelFloatRegisters)
	{
		auto *psFloats = static_cast<float *>(pixelUniforms.cpu);
		psFloats[LookupBlendRegister * 4 + 0] = blend;
	}
	std::memcpy(static_cast<std::uint8_t *>(pixelUniforms.cpu) + LookupPixelFixedOffset, &LookupFixedState, sizeof(LookupFixedState));

	const Render::VertexBufferBinding vertexBinding{vertices.buffer, vertices.offset};
	const Render::TextureBinding sceneBinding{source, LookupSceneSampler};
	const Render::TextureBinding volumeBinding{volume, LookupVolumeSampler};

	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = destination;
	pass.color[0].load = Render::LoadAction::DontCare;
	pass.color[0].store = Render::StoreAction::Store;
	pass.label = "post color lookup";

	Layer.Begin_Pass(pass);
	Layer.Set_Pipeline(LookupPipeline);
	Layer.Set_Viewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f});
	Layer.Set_Scissor({0, 0, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)});
	Layer.Set_Vertex_Buffers(0, &vertexBinding, 1);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, {vertexUniforms.buffer, vertexUniforms.offset, LookupVertexUniformBytes});
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, {pixelUniforms.buffer, pixelUniforms.offset, LookupPixelUniformBytes});
	Layer.Set_Textures(Render::ShaderStage::Pixel, LookupSceneSlot, &sceneBinding, 1);
	Layer.Set_Textures(Render::ShaderStage::Pixel, LookupVolumeSlot, &volumeBinding, 1);
	Render::DrawArguments draw;
	draw.vertexCount = 4;
	Layer.Draw(draw);
	Layer.End_Pass();
	return true;
}

bool W3DLayerPost::Ensure_Glow_Targets()
{
	if (GlowSize <= 0)
		return false;
	Ensure(Glow0);
	Ensure(Glow1);
	Ensure(GlowDepth);
	return static_cast<bool>(Targets[Glow0]) && static_cast<bool>(Targets[Glow1]) && static_cast<bool>(Targets[GlowDepth]);
}

bool W3DLayerPost::Draw_Glow_Blur(Render::TextureId source, Render::TextureId destination, bool vertical,
	const std::vector<W3DLayerGlowTap> &taps)
{
	if (!PipelinesReady || !GlowBlurBlendPipeline || !source || !destination || GlowSize <= 0 || taps.empty())
		return false;

	const float invSize = 1.0f / static_cast<float>(GlowSize);
	const Render::TextureBinding bindings[4] = {
		{source, LinearClamp},
		{source, LinearClamp},
		{source, LinearClamp},
		{source, LinearClamp}
	};

	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = destination;
	pass.color[0].load = Render::LoadAction::DontCare;
	pass.color[0].store = Render::StoreAction::Store;
	pass.label = vertical ? "post glow blur v" : "post glow blur h";

	Layer.Begin_Pass(pass);
	Layer.Set_Viewport({0.0f, 0.0f, static_cast<float>(GlowSize), static_cast<float>(GlowSize), 0.0f, 1.0f});
	Layer.Set_Scissor({0, 0, static_cast<std::uint32_t>(GlowSize), static_cast<std::uint32_t>(GlowSize)});
	Layer.Set_Textures(Render::ShaderStage::Pixel, 0, bindings, 4);

	for (std::size_t batch = 0; batch < taps.size(); batch += 4)
	{
		const Render::TransientAllocation vertexUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, VertexUniformBytes);
		const Render::TransientAllocation pixelUniforms =
			Layer.Allocate_Transient(Render::BufferUsage::Uniform, PixelUniformBytes[ShaderGlowBlur4Tap]);
		if (!vertexUniforms || !pixelUniforms)
		{
			Layer.End_Pass();
			return false;
		}
		std::memset(vertexUniforms.cpu, 0, VertexUniformBytes);
		std::memset(pixelUniforms.cpu, 0, PixelUniformBytes[ShaderGlowBlur4Tap]);
		auto *vsFloats = static_cast<float *>(vertexUniforms.cpu);
		auto *psFloats = static_cast<float *>(pixelUniforms.cpu);
		for (std::size_t k = 0; k < RetailShader::postQuadTaps; ++k)
		{
			const W3DLayerGlowTap tap = (batch + k < taps.size()) ? taps[batch + k] : W3DLayerGlowTap{};
			const float offset = tap.offset * invSize;
			vsFloats[k * 4 + 0] = vertical ? 0.0f : offset;
			vsFloats[k * 4 + 1] = vertical ? offset : 0.0f;
			psFloats[k * 4 + 0] = tap.weight;
			psFloats[k * 4 + 1] = tap.weight;
			psFloats[k * 4 + 2] = tap.weight;
			psFloats[k * 4 + 3] = tap.weight;
		}
		vsFloats[RetailShader::postQuadShiftRegister * 4 + 0] = invSize;
		vsFloats[RetailShader::postQuadShiftRegister * 4 + 1] = invSize;

		Layer.Set_Pipeline(batch == 0 ? Pipelines[ShaderGlowBlur4Tap] : GlowBlurBlendPipeline);
		Layer.Set_Uniforms(Render::ShaderStage::Vertex, {vertexUniforms.buffer, vertexUniforms.offset, VertexUniformBytes});
		Layer.Set_Uniforms(Render::ShaderStage::Pixel,
			{pixelUniforms.buffer, pixelUniforms.offset, PixelUniformBytes[ShaderGlowBlur4Tap]});
		Render::DrawArguments draw;
		draw.vertexCount = 3;
		Layer.Draw(draw);
	}

	Layer.End_Pass();
	return true;
}

bool W3DLayerPost::Draw_Glow_Composite(Render::TextureId source, Render::TextureId destination,
	const Render::Viewport &viewport)
{
	if (!PipelinesReady || !GlowCompositePipeline || !source || !destination || viewport.width <= 0.0f || viewport.height <= 0.0f)
		return false;

	const Render::TransientAllocation vertexUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, VertexUniformBytes);
	const Render::TransientAllocation pixelUniforms =
		Layer.Allocate_Transient(Render::BufferUsage::Uniform, PixelUniformBytes[ShaderCopy]);
	if (!vertexUniforms || !pixelUniforms)
		return false;

	std::memset(vertexUniforms.cpu, 0, VertexUniformBytes);
	std::memset(pixelUniforms.cpu, 0, PixelUniformBytes[ShaderCopy]);
	auto *vsFloats = static_cast<float *>(vertexUniforms.cpu);
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 0] = 1.0f / viewport.width;
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 1] = 1.0f / viewport.height;

	const Render::TextureBinding binding{source, LinearClamp};
	const Render::ScissorRect scissor{
		static_cast<std::int32_t>(viewport.x),
		static_cast<std::int32_t>(viewport.y),
		static_cast<std::uint32_t>(viewport.width),
		static_cast<std::uint32_t>(viewport.height)
	};

	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = destination;
	pass.color[0].load = Render::LoadAction::Load;
	pass.color[0].store = Render::StoreAction::Store;
	pass.label = "post glow composite";

	Layer.Begin_Pass(pass);
	Layer.Set_Pipeline(GlowCompositePipeline);
	Layer.Set_Viewport(viewport);
	Layer.Set_Scissor(scissor);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, {vertexUniforms.buffer, vertexUniforms.offset, VertexUniformBytes});
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, {pixelUniforms.buffer, pixelUniforms.offset, PixelUniformBytes[ShaderCopy]});
	Layer.Set_Textures(Render::ShaderStage::Pixel, 0, &binding, 1);
	Render::DrawArguments draw;
	draw.vertexCount = 3;
	Layer.Draw(draw);
	Layer.End_Pass();
	return true;
}

bool W3DLayerPost::Apply_Glow(Render::TextureId glowSource, Render::TextureId destination, const Render::Viewport &viewport,
	const std::vector<W3DLayerGlowTap> &taps)
{
	if (!destination || GlowSize <= 0 || taps.empty() || viewport.width <= 0.0f || viewport.height <= 0.0f)
		return false;
	if (!Ensure_Glow_Targets() || !Build_Pipelines())
		return false;
	const Render::TextureId source = glowSource ? glowSource : Targets[Glow0];
	if (!Draw_Glow_Blur(source, Targets[Glow1], false, taps))
		return false;
	if (!Draw_Glow_Blur(Targets[Glow1], Targets[Glow0], true, taps))
		return false;
	return Draw_Glow_Composite(Targets[Glow0], destination, viewport);
}

bool W3DLayerPost::Draw_Pass(PassShader shader, Render::TextureId destination, int width, int height,
	const Render::TextureId *sources, std::uint32_t sourceCount, const float (*tapOffsets)[2],
	const float (*pixelConstants)[4], std::uint32_t pixelConstantCount, const char *label)
{
	if (!PipelinesReady || !destination || width <= 0 || height <= 0 || sourceCount == 0 || sourceCount > 4)
		return false;

	const Render::TransientAllocation vertexUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, VertexUniformBytes);
	const Render::TransientAllocation pixelUniforms = Layer.Allocate_Transient(Render::BufferUsage::Uniform, PixelUniformBytes[shader]);
	if (!vertexUniforms || !pixelUniforms)
		return false;

	std::memset(vertexUniforms.cpu, 0, VertexUniformBytes);
	auto *vsFloats = static_cast<float *>(vertexUniforms.cpu);
	if (tapOffsets != nullptr)
	{
		for (std::uint32_t tap = 0; tap < RetailShader::postQuadTaps; ++tap)
		{
			vsFloats[tap * 4 + 0] = tapOffsets[tap][0];
			vsFloats[tap * 4 + 1] = tapOffsets[tap][1];
		}
	}
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 0] = 1.0f / static_cast<float>(width);
	vsFloats[RetailShader::postQuadShiftRegister * 4 + 1] = 1.0f / static_cast<float>(height);

	std::memset(pixelUniforms.cpu, 0, PixelUniformBytes[shader]);
	if (pixelConstants != nullptr && pixelConstantCount > 0)
		std::memcpy(pixelUniforms.cpu, pixelConstants, pixelConstantCount * sizeof(float) * 4u);

	Render::TextureBinding bindings[4] = {};
	for (std::uint32_t slot = 0; slot < sourceCount; ++slot)
	{
		bindings[slot].texture = sources[slot];
		bindings[slot].sampler = LinearClamp;
	}

	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = destination;
	pass.color[0].load = Render::LoadAction::DontCare;
	pass.color[0].store = Render::StoreAction::Store;
	pass.label = label;

	Layer.Begin_Pass(pass);
	Layer.Set_Pipeline(Pipelines[shader]);
	Layer.Set_Viewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f});
	Layer.Set_Scissor({0, 0, static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)});
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, {vertexUniforms.buffer, vertexUniforms.offset, VertexUniformBytes});
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, {pixelUniforms.buffer, pixelUniforms.offset, PixelUniformBytes[shader]});
	Layer.Set_Textures(Render::ShaderStage::Pixel, 0, bindings, sourceCount);
	Render::DrawArguments draw;
	draw.vertexCount = 3;
	Layer.Draw(draw);
	Layer.End_Pass();
	return true;
}

Render::TextureId W3DLayerPost::Next_Composite(Render::TextureId current) const
{
	return current.value == Targets[Composite].value ? Targets[Composite1] : Targets[Composite];
}

bool W3DLayerPost::Draw_Quad_4Tap(PassShader shader, Render::TextureId destination, int width, int height,
	Render::TextureId source, float offsetU, float offsetV, const char *label)
{
	const float taps[RetailShader::postQuadTaps][2] = {
		{-1.5f * offsetU, -1.5f * offsetV},
		{-0.5f * offsetU, -0.5f * offsetV},
		{0.5f * offsetU, 0.5f * offsetV},
		{1.5f * offsetU, 1.5f * offsetV}
	};
	const Render::TextureId sources[4] = {source, source, source, source};
	return Draw_Pass(shader, destination, width, height, sources, 4, taps, nullptr, 0, label);
}

void W3DLayerPost::Resize(int width, int height, int glowSize)
{
	if (width == Width && height == Height && glowSize == GlowSize)
		return;
	Release_Targets();
	Width = width;
	Height = height;
	GlowSize = glowSize;
}

Render::TextureId W3DLayerPost::Apply(Render::TextureId scene, const W3DLayerPostSettings &settings)
{
	const bool envActive = Test_Flag_List() != nullptr || From_Old_Scene_Enabled();
	if (!settings.enabled && !envActive)
		return scene;
	if (!scene || Width <= 0 || Height <= 0)
		return scene;

	if (settings.lookupBlend > 0.0f && static_cast<bool>(settings.lookupVolume))
		Ensure_Lookup_Effect_Loaded();

	const bool doLookup = settings.lookupBlend > 0.0f && static_cast<bool>(settings.lookupVolume) && Has_Lookup_Effect();
	const bool doBloom = settings.bloom;
	const bool doHdr = settings.hdr;
	const bool doFxaa = settings.fxaa;
	const bool anyEffect = doLookup || doBloom || doHdr || doFxaa;
	const bool doCopy = !anyEffect && (settings.copy || envActive);
	if (!anyEffect && !doCopy)
		return scene;

	Ensure_Targets(settings, doCopy);
	const bool needQuadPipelines = doBloom || doHdr || doFxaa || doCopy;
	if (needQuadPipelines && !Build_Pipelines())
		return scene;

	Render::TextureId current = scene;

	if (doLookup)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (!Draw_Lookup(current, settings.lookupVolume, destination, Width, Height, settings.lookupBlend))
			return scene;
		current = destination;
		static bool traced = false;
		if (!traced && std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS"))
		{
			std::fprintf(stderr, "[RetailFX] Drew PostFX_LookupTable Default (%s)\n", settings.lookupName ? settings.lookupName : "");
			traced = true;
		}
	}

	if (doBloom && Targets[Bloom0] && Targets[Bloom1])
	{
		const int bloomW = Target_Width(Bloom0);
		const int bloomH = Target_Height(Bloom0);
		if (!Draw_Pass(ShaderBloomExtract, Targets[Bloom0], bloomW, bloomH, &current, 1, nullptr, nullptr, 0,
				"post bloom extract"))
			return scene;
		if (!Draw_Quad_4Tap(ShaderBloomBlur4Tap, Targets[Bloom1], bloomW, bloomH, Targets[Bloom0],
				1.5f / static_cast<float>(bloomW), 0.0f, "post bloom blur h"))
			return scene;
		if (!Draw_Quad_4Tap(ShaderBloomBlur4Tap, Targets[Bloom0], bloomW, bloomH, Targets[Bloom1],
				0.0f, 1.5f / static_cast<float>(bloomH), "post bloom blur v"))
			return scene;
	}

	if (doBloom || doHdr)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (doBloom && doHdr && Targets[Bloom0])
		{
			const Render::TextureId sources[2] = {current, Targets[Bloom0]};
			if (!Draw_Pass(ShaderBloomCompositeHdr, destination, Width, Height, sources, 2, nullptr, nullptr, 0,
					"post bloom composite hdr"))
				return scene;
		}
		else if (doBloom && Targets[Bloom0])
		{
			const Render::TextureId sources[2] = {current, Targets[Bloom0]};
			if (!Draw_Pass(ShaderBloomComposite, destination, Width, Height, sources, 2, nullptr, nullptr, 0,
					"post bloom composite"))
				return scene;
		}
		else
		{
			if (!Draw_Pass(ShaderToneMapOnly, destination, Width, Height, &current, 1, nullptr, nullptr, 0,
					"post tone map"))
				return scene;
		}
		current = destination;
	}

	if (doFxaa)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (!Draw_Quad_4Tap(ShaderFxaa, destination, Width, Height, current,
				1.0f / static_cast<float>(Width), 1.0f / static_cast<float>(Height), "post fxaa"))
			return scene;
		current = destination;
	}

	if (doCopy)
	{
		const Render::TextureId destination = Next_Composite(current);
		if (!destination)
			return scene;
		if (!Draw_Pass(ShaderCopy, destination, Width, Height, &current, 1, nullptr, nullptr, 0, "post copy"))
			return scene;
		current = destination;
	}

	return current;
}

bool W3DLayerPost::Can_Draw_Into(Render::TextureId texture, int width, int height) const
{
	if (!texture)
		return false;
	for (int index = 0; index < TargetCount; ++index)
	{
		const auto target = static_cast<Target>(index);
		if (target != GlowDepth && Targets[target].value == texture.value)
			return Target_Width(target) == width && Target_Height(target) == height;
	}
	return false;
}

W3DLayerPostCounts W3DLayerPost::Counts() const
{
	W3DLayerPostCounts counts;
	counts.width = Width;
	counts.height = Height;
	counts.glowSize = GlowSize;
	for (int target = 0; target < TargetCount; ++target)
		if (Targets[target])
		{
			++counts.targets;
			counts.bytes += Target_Bytes(static_cast<Target>(target));
		}
	return counts;
}
