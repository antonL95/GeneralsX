#include "W3DDevice/GameClient/W3DLayerTerrainDraw.h"

#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/RenderTextureConvert.h"
#include "WW3D2/RenderTextureDesc.h"
#include "WW3D2/RenderTextureDirtyRect.h"
#include "WW3D2/RetailPass.h"
#include "WW3D2/retailfxstate.h"
#include "RetailShader/EffectState.h"
#include "RetailShader/Translator.h"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <optional>
#include <vector>

namespace
{
static_assert(sizeof(W3DLayerTerrainVertex) == 40);
static_assert(offsetof(W3DLayerTerrainVertex, position) == 0);
static_assert(offsetof(W3DLayerTerrainVertex, normal) == 12);
static_assert(offsetof(W3DLayerTerrainVertex, diffuse) == 24);
static_assert(offsetof(W3DLayerTerrainVertex, uv) == 28);
static_assert(offsetof(W3DLayerTerrainVertex, fill) == 36);
static_assert(sizeof(W3DLayerVegetationVertex) == 44);
static_assert(offsetof(W3DLayerVegetationVertex, position) == 0);
static_assert(offsetof(W3DLayerVegetationVertex, normal) == 12);
static_assert(offsetof(W3DLayerVegetationVertex, uv) == 24);
static_assert(offsetof(W3DLayerVegetationVertex, sway) == 32);
static_assert(offsetof(W3DLayerVegetationVertex, color) == 40);

constexpr std::uint32_t FvfXyzDUv1 = 0x142u;
constexpr std::uint32_t RenderStateLighting = 137u;
constexpr std::uint32_t RenderStateColorVertex = 141u;
constexpr std::uint32_t RenderStateClipping = 136u;
constexpr std::uint32_t RenderStateDiffuseSource = 145u;
constexpr std::uint32_t StageColorOp = 1u;
constexpr std::uint32_t StageColorArg1 = 2u;
constexpr std::uint32_t StageColorArg2 = 3u;
constexpr std::uint32_t StageAlphaOp = 4u;
constexpr std::uint32_t StageAlphaArg1 = 5u;
constexpr std::uint32_t StageAlphaArg2 = 6u;
constexpr std::uint32_t StageTexcoordIndex = 11u;
constexpr float RetailTerrainDepthBias = -0.000001f;

struct AtlasSampleVertex
{
	float x = 0.0f;
	float y = 0.0f;
	float z = 0.0f;
	std::uint32_t diffuse = 0xffffffffu;
	float u = 0.0f;
	float v = 0.0f;
};

void Set_Identity(float (&matrix)[4][4])
{
	std::memset(matrix, 0, sizeof(matrix));
	matrix[0][0] = 1.0f;
	matrix[1][1] = 1.0f;
	matrix[2][2] = 1.0f;
	matrix[3][3] = 1.0f;
}

std::string Safe_Error(std::string *out, const std::string &text)
{
	if (out)
		*out = text;
	return text;
}

void Copy_Registers_To_Constants(const RetailFX::Registers &registers, RetailShader::Constants &constants)
{
	for (unsigned i = 0; i < RetailShader::floatConstantCount; ++i)
		std::memcpy(constants.c[i], registers.floats[i].data(), sizeof(constants.c[i]));
	constants.boolMask = 0;
	for (unsigned i = 0; i < RetailShader::boolConstantCount; ++i)
		constants.setBool(i, registers.booleans[i] != 0);
}

bool Build_Effect_Vertex_Layout(Render::Device &device, Render::EffectVertexFormat format,
	const RetailShader::Interface &vertexInterface, Render::VertexLayoutId &outLayout, std::string &error)
{
	const Render::VertexElements elements = Render::Effect_Elements(format);
	std::vector<Render::ShaderInput> shaderInputs;
	shaderInputs.reserve(vertexInterface.inputs.size());
	for (const RetailShader::VertexInput &input : vertexInterface.inputs)
	{
		Render::VertexUsage usage = Render::VertexUsage::Position;
		if (!Render::Usage_From_D3D(input.usage, usage))
		{
			error = "unsupported terrain shader input usage";
			return false;
		}
		shaderInputs.push_back({input.location, usage, input.usageIndex});
	}
	Render::VertexLayoutDesc layoutDesc;
	if (!Render::Effect_Layout(elements, shaderInputs, layoutDesc))
	{
		error = "terrain vertex shader inputs do not match effect layout";
		return false;
	}
	outLayout = device.Create_Vertex_Layout(layoutDesc);
	if (!outLayout)
	{
		error = "failed to create terrain effect vertex layout";
		return false;
	}
	return true;
}
}

void Box_Filter_A1R5G5B5_Mip(const std::uint16_t *source, std::uint32_t sourceWidth, std::uint32_t sourceHeight,
	std::uint16_t *destination)
{
	const std::uint32_t dstWidth = std::max(1u, sourceWidth >> 1);
	const std::uint32_t dstHeight = std::max(1u, sourceHeight >> 1);
	for (std::uint32_t y = 0; y < dstHeight; ++y)
	{
		const std::uint32_t sy0 = std::min(y * 2, sourceHeight - 1);
		const std::uint32_t sy1 = std::min(sy0 + 1, sourceHeight - 1);
		for (std::uint32_t x = 0; x < dstWidth; ++x)
		{
			const std::uint32_t sx0 = std::min(x * 2, sourceWidth - 1);
			const std::uint32_t sx1 = std::min(sx0 + 1, sourceWidth - 1);
			const std::uint16_t p00 = source[sy0 * sourceWidth + sx0];
			const std::uint16_t p10 = source[sy0 * sourceWidth + sx1];
			const std::uint16_t p01 = source[sy1 * sourceWidth + sx0];
			const std::uint16_t p11 = source[sy1 * sourceWidth + sx1];
			const std::uint32_t r = (((p00 >> 10) & 0x1fu) + ((p10 >> 10) & 0x1fu) +
				((p01 >> 10) & 0x1fu) + ((p11 >> 10) & 0x1fu) + 2u) >> 2;
			const std::uint32_t g = (((p00 >> 5) & 0x1fu) + ((p10 >> 5) & 0x1fu) +
				((p01 >> 5) & 0x1fu) + ((p11 >> 5) & 0x1fu) + 2u) >> 2;
			const std::uint32_t b = ((p00 & 0x1fu) + (p10 & 0x1fu) +
				(p01 & 0x1fu) + (p11 & 0x1fu) + 2u) >> 2;
			const std::uint32_t a = ((p00 >> 15) + (p10 >> 15) + (p01 >> 15) + (p11 >> 15)) >= 2u ? 1u : 0u;
			destination[y * dstWidth + x] = static_cast<std::uint16_t>((a << 15) | (r << 10) | (g << 5) | b);
		}
	}
}

W3DLayerTerrainAtlas Create_Terrain_Atlas(Render::Device &device, std::uint32_t width, std::uint32_t height,
	std::uint32_t levels, const std::uint16_t *level0, bool usePacked16, std::string *error)
{
	W3DLayerTerrainAtlas result;
	if (!level0 || width == 0 || height == 0 || levels == 0)
	{
		Safe_Error(error, "invalid terrain atlas dimensions");
		return result;
	}
	Render::Capabilities caps = device.Caps();
	caps.packed16 = usePacked16 && caps.packed16;

	Render::TextureRequest request;
	request.width = width;
	request.height = height;
	request.requestedLevels = levels;
	request.legacyFormat = Render::LegacyFormat::A1R5G5B5;
	request.role = Render::TextureRole::Sampled;
	request.copySource = true;
	request.copyDestination = true;
	request.label = usePacked16 ? "terrain atlas packed16" : "terrain atlas expanded";

	Render::TexturePlan plan;
	std::string planError;
	if (!Render::Build_Texture_Plan(request, caps, plan, &planError))
	{
		Safe_Error(error, planError);
		return result;
	}
	const Render::TextureId texture = device.Create_Texture(plan.desc);
	if (!texture)
	{
		Safe_Error(error, "device refused terrain atlas creation");
		return result;
	}

	std::vector<std::vector<std::uint16_t>> mipPixels(plan.desc.levels);
	mipPixels[0].assign(level0, level0 + static_cast<std::size_t>(width) * height);
	std::uint32_t mipW = width;
	std::uint32_t mipH = height;
	for (std::uint32_t level = 1; level < plan.desc.levels; ++level)
	{
		const std::uint32_t nextW = std::max(1u, mipW >> 1);
		const std::uint32_t nextH = std::max(1u, mipH >> 1);
		mipPixels[level].resize(static_cast<std::size_t>(nextW) * nextH);
		Box_Filter_A1R5G5B5_Mip(mipPixels[level - 1].data(), mipW, mipH, mipPixels[level].data());
		mipW = nextW;
		mipH = nextH;
	}

	Render::DirtyRectAccumulator dirty =
		Render::DirtyRectAccumulator::From_Texture_Source(plan.desc, Render::LegacyFormat::A1R5G5B5);
	dirty.Mark_All();

	std::vector<Render::DirtyUploadRegion> uploads;
	if (!dirty.Build_Upload_Regions(Render::LegacyFormat::A1R5G5B5, uploads, nullptr, 0, false, &planError))
	{
		device.Release_Texture(texture);
		Safe_Error(error, planError);
		return result;
	}

	for (const Render::DirtyUploadRegion &upload : uploads)
	{
		const std::uint32_t level = upload.region.level;
		const std::uint32_t levelWidth = std::max(1u, width >> level);
		std::vector<std::uint8_t> staging(upload.destinationLayout.totalBytes);
		Render::ConvertSubresourceDesc convert;
		convert.sourceFormat = Render::LegacyFormat::A1R5G5B5;
		convert.width = upload.region.width;
		convert.height = upload.region.height;
		convert.depth = 1;
		convert.source = mipPixels[level].data() + static_cast<std::size_t>(upload.region.y) * levelWidth + upload.region.x;
		convert.sourceRowPitch = levelWidth * sizeof(std::uint16_t);
		convert.destination = staging.data();
		convert.destinationRowPitch = upload.destinationLayout.rowBytes;
		convert.options.supportsPacked16 = caps.packed16;
		if (!Render::Convert_Subresource(convert))
		{
			device.Release_Texture(texture);
			Safe_Error(error, "terrain atlas mip conversion failed");
			return result;
		}
		device.Upload_Texture(texture, upload.region, staging.data(), upload.destinationLayout.rowBytes, 0);
	}

	result.texture = texture;
	result.format = plan.desc.format;
	result.width = plan.desc.width;
	result.height = plan.desc.height;
	result.levels = plan.desc.levels;
	result.totalBytes = plan.totalDestinationBytes;
	return result;
}

W3DLayerTerrainDraw::W3DLayerTerrainDraw(Render::Device &device)
	: Layer(device),
	  Pipelines([&device](const Render::PipelineDesc &desc, std::string *error) { return device.Create_Pipeline(desc, error); })
{
}

W3DLayerTerrainDraw::~W3DLayerTerrainDraw()
{
	Release_Terrain_Variant(PlainTerrain);
	Release_Terrain_Variant(ShadowTerrain);
	Release_Terrain_Variant(Vegetation);
	for (const auto &[key, cached] : FixedShaders)
		if (cached.id)
			Layer.Release_Shader(cached.id);
	FixedShaders.clear();
	if (WhiteTexture)
		Layer.Release_Texture(WhiteTexture);
	WhiteTexture = {};
}

void W3DLayerTerrainDraw::Release_Terrain_Variant(TerrainVariant &variant)
{
	if (variant.vertexShader)
		Layer.Release_Shader(variant.vertexShader);
	if (variant.pixelShader)
		Layer.Release_Shader(variant.pixelShader);
	variant = {};
}

void W3DLayerTerrainDraw::Ensure_White_Texture()
{
	if (WhiteTexture)
		return;
	Render::TextureDesc desc;
	desc.format = Render::PixelFormat::BGRA8;
	desc.width = 1;
	desc.height = 1;
	desc.levels = 1;
	desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopyDestination;
	desc.label = "terrain effect white";
	WhiteTexture = Layer.Create_Texture(desc);
	if (!WhiteTexture)
		return;
	const std::uint8_t white[4] = {255, 255, 255, 255};
	Render::TextureRegion region;
	region.width = 1;
	region.height = 1;
	Layer.Upload_Texture(WhiteTexture, region, white, 4, 0);
}

void W3DLayerTerrainDraw::Begin(const Render::TargetFormats &formats, const Render::Viewport &viewport,
	const Render::ScissorRect &scissor)
{
	Targets = formats;
	CurrentViewport = viewport;
	CurrentScissor = scissor;
	Active = true;
}

void W3DLayerTerrainDraw::End()
{
	Active = false;
}

bool W3DLayerTerrainDraw::Build_Terrain_Variant(const RetailFX::Effect &effect, const RetailFX::Pass &pass,
	bool shadowVariant, TerrainVariant &out, std::string *error)
{
	std::string localError;
	Release_Terrain_Variant(out);

	RetailFX::Pass filteredPass;
	filteredPass.name = pass.name;
	std::optional<RetailFX::Program> vertexProgram;
	std::optional<RetailFX::Program> pixelProgram;

	for (const RetailFX::State &state : pass.states)
	{
		if (state.operation == 146 || state.operation == 147)
		{
			const bool vertex = state.operation == 146;
			const auto expectedType = vertex ? RetailFX::ValueType::VertexShader : RetailFX::ValueType::PixelShader;
			if (state.value.type != expectedType)
			{
				Safe_Error(error, "terrain effect shader state type mismatch");
				return false;
			}
			const std::vector<std::uint8_t> *bytes = &state.resource;
			if (state.resourceUsage == RetailFX::ResourceUsage::ArraySelector)
			{
				if (vertex || state.parameterReference != "PSDefault_Array")
				{
					Safe_Error(error, "unexpected terrain shader array selector");
					return false;
				}
				const unsigned variantIndex = shadowVariant ? 9u : 4u;
				const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
					[&](const RetailFX::Parameter &item) { return item.value.name == state.parameterReference; });
				if (param == effect.parameters.end() || param->value.elements.size() <= variantIndex)
				{
					Safe_Error(error, "terrain effect missing PSDefault_Array variant");
					return false;
				}
				const auto objectIndex = param->value.elements[variantIndex].object;
				if (!objectIndex || *objectIndex >= effect.objects.size())
				{
					Safe_Error(error, "terrain effect PSDefault_Array object missing");
					return false;
				}
				bytes = &effect.objects[*objectIndex];
			}
			else if (state.resourceUsage != RetailFX::ResourceUsage::Program)
			{
				Safe_Error(error, "unsupported terrain shader resource usage");
				return false;
			}
			auto program = RetailFX::readProgram(*bytes, vertex);
			if (!program)
			{
				Safe_Error(error, vertex ? "unreadable terrain vertex shader" : "unreadable terrain pixel shader");
				return false;
			}
			if (vertex)
				vertexProgram = std::move(*program);
			else
				pixelProgram = std::move(*program);
			continue;
		}
		if (state.resourceUsage == RetailFX::ResourceUsage::Program && (state.operation == 3 || state.operation == 13))
			continue;
		filteredPass.states.push_back(state);
	}

	if (!vertexProgram || !pixelProgram || vertexProgram->tokens.empty() || pixelProgram->tokens.empty())
	{
		Safe_Error(error, "terrain effect missing vertex or pixel shader");
		return false;
	}

	const auto prepared = RetailFX::preparePass(filteredPass, localError);
	if (!prepared)
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto parameterDefault = [&](std::string_view name) -> std::optional<RetailFX::ParameterValue> {
		for (const RetailFX::Parameter &item : effect.parameters)
			if (item.value.name == name)
				return RetailFX::ParameterValue{RetailFX::stateValueType(item.value.type), item.value.words};
		return std::nullopt;
	};
	const auto record = RetailFX::evaluatePass(*prepared,
		[](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {}, parameterDefault, localError);
	if (!record)
	{
		Safe_Error(error, localError);
		return false;
	}

	for (const RetailFX::Binding &binding : pixelProgram->bindings)
	{
		if (binding.bank != 3)
			continue;
		const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
			[&](const RetailFX::Parameter &item) { return item.value.name == binding.name; });
		if (param == effect.parameters.end() || binding.count != 1)
		{
			Safe_Error(error, "terrain effect missing sampler parameter " + binding.name);
			return false;
		}
		const auto inputs = RetailFX::stateInputs(param->value.samplerStates, localError);
		if (!inputs)
		{
			Safe_Error(error, localError);
			return false;
		}
		std::vector<RetailShader::StateNote> notes;
		std::vector<RetailShader::DeferredState> deferred;
		const RetailShader::SamplerState samplerState = RetailShader::decodeSampler(*inputs, notes, deferred);
		if (!deferred.empty() || samplerState.texture.empty())
		{
			Safe_Error(error, "terrain effect invalid sampler " + binding.name);
			return false;
		}
		const Render::SamplerId sampler = Layer.Create_Sampler(RetailPass::samplerFor(samplerState));
		if (!sampler)
		{
			Safe_Error(error, "failed to create terrain effect sampler " + binding.name);
			return false;
		}
		EffectSampler entry;
		entry.slot = binding.first;
		entry.texture = samplerState.texture;
		entry.sampler = sampler;
		entry.whiteFallback = samplerState.texture == "ShroudTexture";
		out.samplers.push_back(std::move(entry));
	}

	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto vertexTranslation = RetailShader::translate(vertexProgram->tokens, options, localError);
	if (!vertexTranslation || vertexTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto pixelTranslation = RetailShader::translate(pixelProgram->tokens, options, localError);
	if (!pixelTranslation || pixelTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}

	const Render::EffectVertexFormat layoutFormat =
		shadowVariant ? Render::EffectVertexFormat::ShadowTerrain : Render::EffectVertexFormat::Terrain;
	if (!Build_Effect_Vertex_Layout(Layer, layoutFormat, vertexTranslation->interface, out.vertexLayout, localError))
	{
		Safe_Error(error, localError);
		return false;
	}

	const auto vsLayout = RetailShader::uniformLayout(vertexTranslation->interface);
	Render::ShaderDesc vsDesc;
	vsDesc.stage = Render::ShaderStage::Vertex;
	vsDesc.spirv = vertexTranslation->spirv.data();
	vsDesc.spirvWords = vertexTranslation->spirv.size();
	vsDesc.entryPoint = vertexTranslation->entry.c_str();
	vsDesc.floatRegisters = vsLayout.floatRegisters;
	vsDesc.intRegisters = vsLayout.intRegisters;
	vsDesc.boolRegisters = vsLayout.boolRegisters;
	vsDesc.textureSlotMask = RetailShader::textureSlotMask(vertexTranslation->interface);
	vsDesc.sourceHash = RetailShader::bytecodeHash(vertexProgram->tokens);
	vsDesc.label = shadowVariant ? "terrain shadow vs" : "terrain plain vs";
	out.vertexShader = Layer.Create_Shader(vsDesc, &localError);
	if (!out.vertexShader)
	{
		Release_Terrain_Variant(out);
		Safe_Error(error, localError);
		return false;
	}

	const auto psLayout = RetailShader::uniformLayout(pixelTranslation->interface);
	Render::ShaderDesc psDesc;
	psDesc.stage = Render::ShaderStage::Pixel;
	psDesc.spirv = pixelTranslation->spirv.data();
	psDesc.spirvWords = pixelTranslation->spirv.size();
	psDesc.entryPoint = pixelTranslation->entry.c_str();
	psDesc.floatRegisters = psLayout.floatRegisters;
	psDesc.intRegisters = psLayout.intRegisters;
	psDesc.boolRegisters = psLayout.boolRegisters;
	psDesc.textureSlotMask = RetailShader::textureSlotMask(pixelTranslation->interface);
	psDesc.sourceHash = RetailShader::bytecodeHash(pixelProgram->tokens);
	psDesc.label = shadowVariant ? "terrain shadow ps" : "terrain plain ps";
	out.pixelShader = Layer.Create_Shader(psDesc, &localError);
	if (!out.pixelShader)
	{
		Release_Terrain_Variant(out);
		Safe_Error(error, localError);
		return false;
	}

	out.vertexProgram = std::move(*vertexProgram);
	out.pixelProgram = std::move(*pixelProgram);
	out.vertexInterface = vertexTranslation->interface;
	out.pixelInterface = pixelTranslation->interface;
	out.passState = record->state;
	out.ready = true;
	return true;
}

bool W3DLayerTerrainDraw::Configure_Terrain_Effect(const RetailFX::Effect &effect, std::string *error)
{
	Release_Terrain_Variant(PlainTerrain);
	Release_Terrain_Variant(ShadowTerrain);
	Ensure_White_Texture();

	const auto technique = std::find_if(effect.techniques.begin(), effect.techniques.end(),
		[](const RetailFX::Technique &item) { return item.name == "Default"; });
	if (technique == effect.techniques.end() || technique->passes.size() != 1)
	{
		Safe_Error(error, "terrain effect missing single-pass Default technique");
		return false;
	}

	std::string plainError;
	std::string shadowError;
	const bool plainOk = Build_Terrain_Variant(effect, technique->passes.front(), false, PlainTerrain, &plainError);
	const bool shadowOk = Build_Terrain_Variant(effect, technique->passes.front(), true, ShadowTerrain, &shadowError);
	if (!plainOk && !shadowOk)
	{
		Safe_Error(error, plainError.empty() ? shadowError : plainError);
		return false;
	}
	return true;
}

bool W3DLayerTerrainDraw::Terrain_Effect_Ready(bool shadowPass) const
{
	return shadowPass ? ShadowTerrain.ready : PlainTerrain.ready;
}

bool W3DLayerTerrainDraw::Draw_Retail_Terrain(const W3DLayerRetailTerrainCall &call, std::string *error)
{
	const TerrainVariant &variant = call.shadowPass ? ShadowTerrain : PlainTerrain;
	if (!Active || !variant.ready || !call.quadIndices || call.blocks.empty() || !call.setBinding || !call.getTexture)
	{
		Safe_Error(error, "retail terrain draw inactive or incomplete");
		return false;
	}
	if (!call.thirdIndices.empty() && (!call.thirdAtlas || call.thirdVertices.empty()))
	{
		Safe_Error(error, "retail terrain third pass missing vertices or atlas");
		return false;
	}

	RetailFX::Registers vertexRegs;
	RetailFX::Registers pixelRegs;
	if (!RetailFX::fillRegisters(variant.vertexProgram, call.setBinding, vertexRegs) ||
		!RetailFX::fillRegisters(variant.pixelProgram, call.setBinding, pixelRegs))
	{
		Safe_Error(error, "failed to evaluate terrain effect registers");
		return false;
	}

	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
	Copy_Registers_To_Constants(vertexRegs, vertexConstants);
	Copy_Registers_To_Constants(pixelRegs, pixelConstants);
	RetailPass::fixedUniformsFor(variant.passState, pixelConstants.fixed);
	const Render::UniformBinding vsUniform = Pack_Constants(variant.vertexInterface, vertexConstants);
	const Render::UniformBinding psUniform = Pack_Constants(variant.pixelInterface, pixelConstants);
	if (!vsUniform.buffer || !psUniform.buffer)
	{
		Safe_Error(error, "failed to allocate retail terrain uniforms");
		return false;
	}

	Ensure_White_Texture();
	std::vector<std::pair<std::uint32_t, Render::TextureBinding>> boundTextures;
	boundTextures.reserve(variant.samplers.size());
	Render::SamplerId slot0Sampler;
	for (const EffectSampler &sampler : variant.samplers)
	{
		Render::TextureId texture = sampler.whiteFallback ? WhiteTexture : call.getTexture(sampler.texture);
		if (!texture && sampler.texture == "CloudTexture")
			texture = WhiteTexture;
		if (!texture)
		{
			Safe_Error(error, "missing retail terrain texture " + sampler.texture);
			return false;
		}
		if (sampler.slot == 0)
			slot0Sampler = sampler.sampler;
		boundTextures.push_back({sampler.slot, Render::TextureBinding{texture, sampler.sampler}});
	}

	Render::PipelineDesc baseDesc;
	baseDesc.vertexShader = variant.vertexShader;
	baseDesc.pixelShader = variant.pixelShader;
	baseDesc.vertexLayout = variant.vertexLayout;
	baseDesc.targets = Targets;
	baseDesc.topology = Render::Topology::TriangleList;
	baseDesc.label = call.shadowPass ? "terrain retail shadow base" : "terrain retail base";
	std::vector<RetailPass::Issue> issues;
	baseDesc = RetailPass::pipelineFor(variant.passState, baseDesc, &issues);
	if (!issues.empty())
	{
		Safe_Error(error, issues.front().reason);
		return false;
	}
	baseDesc.blend[0].enabled = false;
	baseDesc.blend[0].writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
	baseDesc.depthStencil.depthWrite = false;
	baseDesc.raster.depthBias = true;

	std::string localError;
	const Render::PipelineId basePipeline = Pipelines.Get(baseDesc, &localError);
	if (!basePipeline)
	{
		Safe_Error(error, localError);
		return false;
	}

	const bool hasBlendBlocks = std::any_of(call.blocks.begin(), call.blocks.end(),
		[](const W3DLayerTerrainBlockDraw &block) { return block.blendVertices && block.blendIndexCount > 0; });
	const bool needsBlendPipeline = hasBlendBlocks || !call.thirdIndices.empty();
	Render::PipelineId blendPipeline;
	if (needsBlendPipeline)
	{
		Render::PipelineDesc blendDesc = baseDesc;
		blendDesc.blend[0].enabled = true;
		blendDesc.blend[0].sourceColor = Render::BlendFactor::SourceAlpha;
		blendDesc.blend[0].destinationColor = Render::BlendFactor::InverseSourceAlpha;
		blendDesc.blend[0].colorOperation = Render::BlendOperation::Add;
		blendDesc.blend[0].sourceAlpha = Render::BlendFactor::SourceAlpha;
		blendDesc.blend[0].destinationAlpha = Render::BlendFactor::InverseSourceAlpha;
		blendDesc.blend[0].alphaOperation = Render::BlendOperation::Add;
		blendDesc.blend[0].writeMask = Render::ColorWriteRed | Render::ColorWriteGreen | Render::ColorWriteBlue;
		blendDesc.label = call.shadowPass ? "terrain retail shadow blend" : "terrain retail blend";
		blendPipeline = Pipelines.Get(blendDesc, &localError);
		if (!blendPipeline)
		{
			Safe_Error(error, localError);
			return false;
		}
	}

	const Render::DepthBias terrainBias{RetailTerrainDepthBias, 0.0f, 0.0f};
	Layer.Set_Pipeline(basePipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias(terrainBias);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
	for (const auto &[slot, binding] : boundTextures)
		Layer.Set_Textures(Render::ShaderStage::Pixel, slot, &binding, 1);
	Layer.Set_Index_Buffer(call.quadIndices, 0, Render::IndexFormat::UInt32);

	for (const W3DLayerTerrainBlockDraw &block : call.blocks)
	{
		if (!block.baseVertices || block.baseIndexCount == 0)
			continue;
		const Render::VertexBufferBinding vb{block.baseVertices, 0};
		Layer.Set_Vertex_Buffers(0, &vb, 1);
		Render::DrawIndexedArguments args;
		args.indexCount = block.baseIndexCount;
		Layer.Draw_Indexed(args);
		++FrameCounts.terrainBaseDraws;
	}

	if (needsBlendPipeline)
	{
		Layer.Set_Pipeline(blendPipeline);
		Layer.Set_Viewport(CurrentViewport);
		Layer.Set_Scissor(CurrentScissor);
		Layer.Set_Depth_Bias(terrainBias);
		Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
		Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
		for (const auto &[slot, binding] : boundTextures)
			Layer.Set_Textures(Render::ShaderStage::Pixel, slot, &binding, 1);
		Layer.Set_Index_Buffer(call.quadIndices, 0, Render::IndexFormat::UInt32);

		for (const W3DLayerTerrainBlockDraw &block : call.blocks)
		{
			if (!block.blendVertices || block.blendIndexCount == 0)
				continue;
			const Render::VertexBufferBinding vb{block.blendVertices, 0};
			Layer.Set_Vertex_Buffers(0, &vb, 1);
			Render::DrawIndexedArguments args;
			args.indexCount = block.blendIndexCount;
			Layer.Draw_Indexed(args);
			++FrameCounts.terrainBlendDraws;
		}

		if (!call.thirdIndices.empty())
		{
			const auto vbBytes = static_cast<std::uint32_t>(call.thirdVertices.size_bytes());
			const auto ibBytes = static_cast<std::uint32_t>(call.thirdIndices.size_bytes());
			const Render::TransientAllocation thirdVb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
			const Render::TransientAllocation thirdIb = Layer.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
			if (!thirdVb || !thirdIb || !slot0Sampler)
			{
				Safe_Error(error, "failed to allocate retail terrain third pass buffers");
				return false;
			}
			std::memcpy(thirdVb.cpu, call.thirdVertices.data(), vbBytes);
			std::memcpy(thirdIb.cpu, call.thirdIndices.data(), ibBytes);
			const Render::TextureBinding thirdBinding{call.thirdAtlas, slot0Sampler};
			Layer.Set_Textures(Render::ShaderStage::Pixel, 0, &thirdBinding, 1);
			const Render::VertexBufferBinding vb{thirdVb.buffer, thirdVb.offset};
			Layer.Set_Vertex_Buffers(0, &vb, 1);
			Layer.Set_Index_Buffer(thirdIb.buffer, thirdIb.offset, Render::IndexFormat::UInt32);
			Render::DrawIndexedArguments args;
			args.indexCount = static_cast<std::uint32_t>(call.thirdIndices.size());
			Layer.Draw_Indexed(args);
			++FrameCounts.terrainThirdDraws;
		}
	}

	Layer.Set_Depth_Bias({});
	return true;
}

bool W3DLayerTerrainDraw::Build_Vegetation_Variant(const RetailFX::Effect &effect, const RetailFX::Pass &pass,
	TerrainVariant &out, std::string *error)
{
	std::string localError;
	Release_Terrain_Variant(out);

	RetailFX::Pass filteredPass;
	filteredPass.name = pass.name;
	std::optional<RetailFX::Program> vertexProgram;
	std::optional<RetailFX::Program> pixelProgram;

	for (const RetailFX::State &state : pass.states)
	{
		if (state.operation == 146 || state.operation == 147)
		{
			const bool vertex = state.operation == 146;
			const auto expectedType = vertex ? RetailFX::ValueType::VertexShader : RetailFX::ValueType::PixelShader;
			if (state.value.type != expectedType)
			{
				Safe_Error(error, "vegetation effect shader state type mismatch");
				return false;
			}
			const std::vector<std::uint8_t> *bytes = &state.resource;
			if (state.resourceUsage == RetailFX::ResourceUsage::ArraySelector)
			{
				if (vertex || state.parameterReference != "PS_Array")
				{
					Safe_Error(error, "unexpected vegetation shader array selector");
					return false;
				}
				const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
					[&](const RetailFX::Parameter &item) { return item.value.name == state.parameterReference; });
				if (param == effect.parameters.end() || param->value.elements.empty())
				{
					Safe_Error(error, "vegetation effect missing PS_Array[0]");
					return false;
				}
				const auto objectIndex = param->value.elements[0].object;
				if (!objectIndex || *objectIndex >= effect.objects.size())
				{
					Safe_Error(error, "vegetation effect PS_Array[0] object missing");
					return false;
				}
				bytes = &effect.objects[*objectIndex];
			}
			else if (state.resourceUsage != RetailFX::ResourceUsage::Program)
			{
				Safe_Error(error, "unsupported vegetation shader resource usage");
				return false;
			}
			auto program = RetailFX::readProgram(*bytes, vertex);
			if (!program)
			{
				Safe_Error(error, vertex ? "unreadable vegetation vertex shader" : "unreadable vegetation pixel shader");
				return false;
			}
			if (vertex)
				vertexProgram = std::move(*program);
			else
				pixelProgram = std::move(*program);
			continue;
		}
		if (state.resourceUsage == RetailFX::ResourceUsage::Program && state.operation == 13)
			continue;
		filteredPass.states.push_back(state);
	}

	if (!vertexProgram || !pixelProgram || vertexProgram->tokens.empty() || pixelProgram->tokens.empty())
	{
		Safe_Error(error, "vegetation effect missing vertex or pixel shader");
		return false;
	}

	const auto prepared = RetailFX::preparePass(filteredPass, localError);
	if (!prepared)
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto parameterDefault = [&](std::string_view name) -> std::optional<RetailFX::ParameterValue> {
		for (const RetailFX::Parameter &item : effect.parameters)
			if (item.value.name == name)
				return RetailFX::ParameterValue{RetailFX::stateValueType(item.value.type), item.value.words};
		return std::nullopt;
	};
	const auto record = RetailFX::evaluatePass(*prepared,
		[](const RetailFX::Binding &, std::span<RetailFX::Register>, std::span<int>) {}, parameterDefault, localError);
	if (!record)
	{
		Safe_Error(error, localError);
		return false;
	}

	for (const RetailFX::Binding &binding : pixelProgram->bindings)
	{
		if (binding.bank != 3)
			continue;
		const auto param = std::find_if(effect.parameters.begin(), effect.parameters.end(),
			[&](const RetailFX::Parameter &item) { return item.value.name == binding.name; });
		if (param == effect.parameters.end() || binding.count != 1)
		{
			Safe_Error(error, "vegetation effect missing sampler parameter " + binding.name);
			return false;
		}
		const auto inputs = RetailFX::stateInputs(param->value.samplerStates, localError);
		if (!inputs)
		{
			Safe_Error(error, localError);
			return false;
		}
		std::vector<RetailShader::StateNote> notes;
		std::vector<RetailShader::DeferredState> deferred;
		const RetailShader::SamplerState samplerState = RetailShader::decodeSampler(*inputs, notes, deferred);
		if (!deferred.empty() || samplerState.texture.empty())
		{
			Safe_Error(error, "vegetation effect invalid sampler " + binding.name);
			return false;
		}
		const Render::SamplerId sampler = Layer.Create_Sampler(RetailPass::samplerFor(samplerState));
		if (!sampler)
		{
			Safe_Error(error, "failed to create vegetation sampler " + binding.name);
			return false;
		}
		EffectSampler entry;
		entry.slot = binding.first;
		entry.texture = samplerState.texture;
		entry.sampler = sampler;
		entry.whiteFallback = false;
		out.samplers.push_back(std::move(entry));
	}

	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto vertexTranslation = RetailShader::translate(vertexProgram->tokens, options, localError);
	if (!vertexTranslation || vertexTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}
	const auto pixelTranslation = RetailShader::translate(pixelProgram->tokens, options, localError);
	if (!pixelTranslation || pixelTranslation->spirv.empty())
	{
		Safe_Error(error, localError);
		return false;
	}

	if (!Build_Effect_Vertex_Layout(Layer, Render::EffectVertexFormat::Vegetation, vertexTranslation->interface,
		out.vertexLayout, localError))
	{
		Safe_Error(error, localError);
		return false;
	}

	const auto vsLayout = RetailShader::uniformLayout(vertexTranslation->interface);
	Render::ShaderDesc vsDesc;
	vsDesc.stage = Render::ShaderStage::Vertex;
	vsDesc.spirv = vertexTranslation->spirv.data();
	vsDesc.spirvWords = vertexTranslation->spirv.size();
	vsDesc.entryPoint = vertexTranslation->entry.c_str();
	vsDesc.floatRegisters = vsLayout.floatRegisters;
	vsDesc.intRegisters = vsLayout.intRegisters;
	vsDesc.boolRegisters = vsLayout.boolRegisters;
	vsDesc.textureSlotMask = RetailShader::textureSlotMask(vertexTranslation->interface);
	vsDesc.sourceHash = RetailShader::bytecodeHash(vertexProgram->tokens);
	vsDesc.label = "terrain vegetation vs";
	out.vertexShader = Layer.Create_Shader(vsDesc, &localError);
	if (!out.vertexShader)
	{
		Release_Terrain_Variant(out);
		Safe_Error(error, localError);
		return false;
	}

	const auto psLayout = RetailShader::uniformLayout(pixelTranslation->interface);
	Render::ShaderDesc psDesc;
	psDesc.stage = Render::ShaderStage::Pixel;
	psDesc.spirv = pixelTranslation->spirv.data();
	psDesc.spirvWords = pixelTranslation->spirv.size();
	psDesc.entryPoint = pixelTranslation->entry.c_str();
	psDesc.floatRegisters = psLayout.floatRegisters;
	psDesc.intRegisters = psLayout.intRegisters;
	psDesc.boolRegisters = psLayout.boolRegisters;
	psDesc.textureSlotMask = RetailShader::textureSlotMask(pixelTranslation->interface);
	psDesc.sourceHash = RetailShader::bytecodeHash(pixelProgram->tokens);
	psDesc.label = "terrain vegetation ps";
	out.pixelShader = Layer.Create_Shader(psDesc, &localError);
	if (!out.pixelShader)
	{
		Release_Terrain_Variant(out);
		Safe_Error(error, localError);
		return false;
	}

	out.vertexProgram = std::move(*vertexProgram);
	out.pixelProgram = std::move(*pixelProgram);
	out.vertexInterface = vertexTranslation->interface;
	out.pixelInterface = pixelTranslation->interface;
	out.passState = record->state;
	out.ready = true;
	return true;
}

bool W3DLayerTerrainDraw::Configure_Vegetation_Effect(const RetailFX::Effect &effect, std::string *error)
{
	Release_Terrain_Variant(Vegetation);
	Ensure_White_Texture();

	const auto technique = std::find_if(effect.techniques.begin(), effect.techniques.end(),
		[](const RetailFX::Technique &item) { return item.name == "Default"; });
	if (technique == effect.techniques.end() || technique->passes.size() != 1)
	{
		Safe_Error(error, "vegetation effect missing single-pass Default technique");
		return false;
	}
	return Build_Vegetation_Variant(effect, technique->passes.front(), Vegetation, error);
}

bool W3DLayerTerrainDraw::Draw_Retail_Vegetation(const W3DLayerVegetationCall &call, std::string *error)
{
	if (!Active || !Vegetation.ready || call.vertices.empty() || call.indices.empty() || !call.setBinding || !call.getTexture)
	{
		Safe_Error(error, "retail vegetation draw inactive or incomplete");
		return false;
	}

	RetailFX::Registers vertexRegs;
	RetailFX::Registers pixelRegs;
	if (!RetailFX::fillRegisters(Vegetation.vertexProgram, call.setBinding, vertexRegs) ||
		!RetailFX::fillRegisters(Vegetation.pixelProgram, call.setBinding, pixelRegs))
	{
		Safe_Error(error, "failed to evaluate vegetation effect registers");
		return false;
	}

	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
	Copy_Registers_To_Constants(vertexRegs, vertexConstants);
	Copy_Registers_To_Constants(pixelRegs, pixelConstants);
	RetailPass::fixedUniformsFor(Vegetation.passState, pixelConstants.fixed);
	const Render::UniformBinding vsUniform = Pack_Constants(Vegetation.vertexInterface, vertexConstants);
	const Render::UniformBinding psUniform = Pack_Constants(Vegetation.pixelInterface, pixelConstants);
	if (!vsUniform.buffer || !psUniform.buffer)
	{
		Safe_Error(error, "failed to allocate vegetation uniforms");
		return false;
	}

	Ensure_White_Texture();
	std::vector<std::pair<std::uint32_t, Render::TextureBinding>> boundTextures;
	boundTextures.reserve(Vegetation.samplers.size());
	for (const EffectSampler &sampler : Vegetation.samplers)
	{
		Render::TextureId texture = call.getTexture(sampler.texture);
		if (!texture && sampler.texture == "CloudTexture")
			texture = WhiteTexture;
		if (!texture)
		{
			Safe_Error(error, "missing retail vegetation texture " + sampler.texture);
			return false;
		}
		boundTextures.push_back({sampler.slot, Render::TextureBinding{texture, sampler.sampler}});
	}

	Render::PipelineDesc desc;
	desc.vertexShader = Vegetation.vertexShader;
	desc.pixelShader = Vegetation.pixelShader;
	desc.vertexLayout = Vegetation.vertexLayout;
	desc.targets = Targets;
	desc.topology = Render::Topology::TriangleList;
	desc.label = "terrain retail vegetation";
	std::vector<RetailPass::Issue> issues;
	desc = RetailPass::pipelineFor(Vegetation.passState, desc, &issues);
	if (!issues.empty())
	{
		Safe_Error(error, issues.front().reason);
		return false;
	}
	desc.blend[0].enabled = false;
	desc.raster.cull = Render::CullMode::None;

	std::string localError;
	const Render::PipelineId pipeline = Pipelines.Get(desc, &localError);
	if (!pipeline)
	{
		Safe_Error(error, localError);
		return false;
	}

	const auto vbBytes = static_cast<std::uint32_t>(call.vertices.size_bytes());
	const auto ibBytes = static_cast<std::uint32_t>(call.indices.size_bytes());
	const Render::TransientAllocation vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, vbBytes);
	const Render::TransientAllocation ib = Layer.Allocate_Transient(Render::BufferUsage::Index, ibBytes);
	if (!vb || !ib)
	{
		Safe_Error(error, "failed to allocate vegetation geometry");
		return false;
	}
	std::memcpy(vb.cpu, call.vertices.data(), vbBytes);
	std::memcpy(ib.cpu, call.indices.data(), ibBytes);

	Layer.Set_Pipeline(pipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias({});
	const Render::VertexBufferBinding vertexBinding{vb.buffer, vb.offset};
	Layer.Set_Vertex_Buffers(0, &vertexBinding, 1);
	Layer.Set_Index_Buffer(ib.buffer, ib.offset, Render::IndexFormat::UInt16);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
	for (const auto &[slot, binding] : boundTextures)
		Layer.Set_Textures(Render::ShaderStage::Pixel, slot, &binding, 1);
	Render::DrawIndexedArguments args;
	args.indexCount = static_cast<std::uint32_t>(call.indices.size());
	Layer.Draw_Indexed(args);
	++FrameCounts.vegetationDraws;
	return true;
}

Render::VertexLayoutId W3DLayerTerrainDraw::Fvf_Layout(std::uint32_t fvf)
{
	auto [found, inserted] = FvfLayouts.try_emplace(fvf);
	if (inserted)
	{
		Render::VertexLayoutDesc desc;
		if (Render::Layout_From_Fvf(fvf, desc))
			found->second = Layer.Create_Vertex_Layout(desc);
	}
	return found->second;
}

const W3DLayerTerrainDraw::CachedShader *W3DLayerTerrainDraw::Fixed_Shader(Render::ShaderStage stage,
	const RetailShader::FixedDrawState &fixed, std::string *error)
{
	std::string localError;
	std::uint64_t hash = 0;
	if (stage == Render::ShaderStage::Vertex)
	{
		const auto key = RetailShader::fixedVertexKey(fixed, true, localError);
		if (!key)
		{
			Safe_Error(error, localError);
			return nullptr;
		}
		hash = RetailShader::fixedKeyHash(*key);
		if (const auto existing = FixedShaders.find({stage, hash}); existing != FixedShaders.end())
			return &existing->second;
		RetailShader::Options options;
		options.spirvWriter = RetailShader::SpirvWriter::Own;
		const auto translation = RetailShader::fixedVertexShader(*key, localError, options);
		if (!translation || translation->spirv.empty())
		{
			Safe_Error(error, localError);
			return nullptr;
		}
		const auto layout = RetailShader::uniformLayout(translation->interface);
		Render::ShaderDesc desc;
		desc.stage = stage;
		desc.spirv = translation->spirv.data();
		desc.spirvWords = translation->spirv.size();
		desc.entryPoint = translation->entry.c_str();
		desc.floatRegisters = layout.floatRegisters;
		desc.intRegisters = layout.intRegisters;
		desc.boolRegisters = layout.boolRegisters;
		desc.textureSlotMask = RetailShader::textureSlotMask(translation->interface);
		desc.sourceHash = hash;
		desc.label = "terrain fixed vertex";
		const Render::ShaderId id = Layer.Create_Shader(desc, &localError);
		if (!id)
		{
			Safe_Error(error, localError);
			return nullptr;
		}
		auto [placed, ok] = FixedShaders.emplace(std::make_pair(stage, hash), CachedShader{id, translation->interface});
		return &placed->second;
	}

	const auto key = RetailShader::fixedPixelKey(fixed, localError);
	if (!key)
	{
		Safe_Error(error, localError);
		return nullptr;
	}
	hash = RetailShader::fixedKeyHash(*key);
	if (const auto existing = FixedShaders.find({stage, hash}); existing != FixedShaders.end())
		return &existing->second;
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto translation = RetailShader::fixedPixelShader(*key, localError, options);
	if (!translation || translation->spirv.empty())
	{
		Safe_Error(error, localError);
		return nullptr;
	}
	const auto layout = RetailShader::uniformLayout(translation->interface);
	Render::ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = translation->spirv.data();
	desc.spirvWords = translation->spirv.size();
	desc.entryPoint = translation->entry.c_str();
	desc.floatRegisters = layout.floatRegisters;
	desc.intRegisters = layout.intRegisters;
	desc.boolRegisters = layout.boolRegisters;
	desc.textureSlotMask = RetailShader::textureSlotMask(translation->interface);
	desc.sourceHash = hash;
	desc.label = "terrain fixed pixel";
	const Render::ShaderId id = Layer.Create_Shader(desc, &localError);
	if (!id)
	{
		Safe_Error(error, localError);
		return nullptr;
	}
	auto [placed, ok] = FixedShaders.emplace(std::make_pair(stage, hash), CachedShader{id, translation->interface});
	return &placed->second;
}

Render::UniformBinding W3DLayerTerrainDraw::Pack_Constants(const RetailShader::Interface &interface,
	const RetailShader::Constants &constants)
{
	const auto layout = RetailShader::uniformLayout(interface);
	const auto bytes = constants.pack(layout);
	const auto size = static_cast<std::uint32_t>(bytes.size());
	const Render::TransientAllocation allocation = Layer.Allocate_Transient(Render::BufferUsage::Uniform, size);
	if (!allocation)
		return {};
	std::memcpy(allocation.cpu, bytes.data(), bytes.size());
	return {allocation.buffer, allocation.offset, size};
}

bool W3DLayerTerrainDraw::Draw_Fixed(const W3DLayerFixedTerrainCall &call, std::string *error)
{
	if (!Active || !call.vertexBuffer || !call.indexBuffer || call.indexCount == 0)
	{
		Safe_Error(error, "terrain fixed draw inactive or missing geometry");
		return false;
	}
	std::string localError;
	std::uint32_t stride = 0;
	auto elements = RetailShader::fvfElements(call.fvf, stride, localError);
	const Render::VertexLayoutId vertexLayout = Fvf_Layout(call.fvf);
	if (!elements || !vertexLayout)
	{
		Safe_Error(error, localError.empty() ? "unsupported terrain FVF" : localError);
		return false;
	}

	RetailShader::FixedDrawState fixed = call.fixed;
	fixed.elements = std::move(*elements);
	fixed.viewport[0] = CurrentViewport.x;
	fixed.viewport[1] = CurrentViewport.y;
	fixed.viewport[2] = CurrentViewport.width;
	fixed.viewport[3] = CurrentViewport.height;

	const CachedShader *vertex = Fixed_Shader(Render::ShaderStage::Vertex, fixed, &localError);
	if (!vertex)
	{
		Safe_Error(error, localError);
		return false;
	}
	const CachedShader *pixel = Fixed_Shader(Render::ShaderStage::Pixel, fixed, &localError);
	if (!pixel)
	{
		Safe_Error(error, localError);
		return false;
	}

	Render::PipelineDesc desc;
	desc.vertexShader = vertex->id;
	desc.pixelShader = pixel->id;
	desc.vertexLayout = vertexLayout;
	desc.targets = Targets;
	desc.blend[0] = call.blend;
	desc.depthStencil = call.depthStencil;
	desc.raster = call.raster;
	desc.topology = call.topology;
	desc.label = call.label;
	const Render::PipelineId pipeline = Pipelines.Get(desc, &localError);
	if (!pipeline)
	{
		Safe_Error(error, localError);
		return false;
	}

	RetailShader::Constants vertexConstants;
	RetailShader::Constants pixelConstants;
	RetailShader::fixedVertexConstants(fixed, vertexConstants);
	RetailShader::fixedPixelConstants(fixed, pixelConstants);
	const Render::UniformBinding vsUniform = Pack_Constants(vertex->interface, vertexConstants);
	const Render::UniformBinding psUniform = Pack_Constants(pixel->interface, pixelConstants);
	if (!vsUniform.buffer || !psUniform.buffer)
	{
		Safe_Error(error, "failed to allocate terrain fixed uniforms");
		return false;
	}

	Layer.Set_Pipeline(pipeline);
	Layer.Set_Viewport(CurrentViewport);
	Layer.Set_Scissor(CurrentScissor);
	Layer.Set_Depth_Bias({});
	const Render::VertexBufferBinding vertexBinding{call.vertexBuffer, call.vertexOffset};
	Layer.Set_Vertex_Buffers(0, &vertexBinding, 1);
	Layer.Set_Index_Buffer(call.indexBuffer, call.indexOffset, call.indexFormat);
	Layer.Set_Uniforms(Render::ShaderStage::Vertex, vsUniform);
	Layer.Set_Uniforms(Render::ShaderStage::Pixel, psUniform);
	for (const RetailShader::TextureUse &use : pixel->interface.textures)
	{
		if (use.slot >= call.textures.size() || !call.textures[use.slot].texture || !call.textures[use.slot].sampler)
		{
			Safe_Error(error, "missing terrain fixed texture binding");
			return false;
		}
		Layer.Set_Textures(Render::ShaderStage::Pixel, use.slot, &call.textures[use.slot], 1);
	}
	Render::DrawIndexedArguments args;
	args.indexCount = call.indexCount;
	args.firstIndex = call.firstIndex;
	args.baseVertex = call.baseVertex;
	Layer.Draw_Indexed(args);
	return true;
}

bool W3DLayerTerrainDraw::Draw_Atlas_Sample(Render::TextureId atlas, const Render::SamplerDesc &samplerDesc,
	float minU, float minV, float maxU, float maxV, std::string *error)
{
	if (!Active || !atlas)
	{
		Safe_Error(error, "atlas sample inactive or missing texture");
		return false;
	}
	const Render::SamplerId sampler = Layer.Create_Sampler(samplerDesc);
	if (!sampler)
	{
		Safe_Error(error, "failed to create atlas sampler");
		return false;
	}

	const AtlasSampleVertex quad[4] = {
		{-1.0f, 1.0f, 0.5f, 0xffffffffu, minU, minV},
		{1.0f, 1.0f, 0.5f, 0xffffffffu, maxU, minV},
		{1.0f, -1.0f, 0.5f, 0xffffffffu, maxU, maxV},
		{-1.0f, -1.0f, 0.5f, 0xffffffffu, minU, maxV}
	};
	const std::uint16_t indices[6] = {0, 1, 2, 0, 2, 3};
	const Render::TransientAllocation vb = Layer.Allocate_Transient(Render::BufferUsage::Vertex, sizeof(quad));
	const Render::TransientAllocation ib = Layer.Allocate_Transient(Render::BufferUsage::Index, sizeof(indices));
	if (!vb || !ib)
	{
		Safe_Error(error, "failed to allocate atlas sample quad");
		return false;
	}
	std::memcpy(vb.cpu, quad, sizeof(quad));
	std::memcpy(ib.cpu, indices, sizeof(indices));

	W3DLayerFixedTerrainCall call;
	call.fvf = FvfXyzDUv1;
	call.vertexBuffer = vb.buffer;
	call.vertexOffset = vb.offset;
	call.indexBuffer = ib.buffer;
	call.indexOffset = ib.offset;
	call.indexCount = 6;
	Set_Identity(call.fixed.world);
	Set_Identity(call.fixed.view);
	Set_Identity(call.fixed.projection);
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		Set_Identity(call.fixed.texture[stage]);
	call.fixed.render[RenderStateClipping] = 1u;
	call.fixed.render[RenderStateLighting] = 0u;
	call.fixed.render[RenderStateColorVertex] = 1u;
	call.fixed.render[RenderStateDiffuseSource] = 1u;
	call.fixed.stage[0][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	call.fixed.stage[0][StageColorArg1] = RetailShader::StageArgument::Texture;
	call.fixed.stage[0][StageColorArg2] = RetailShader::StageArgument::Diffuse;
	call.fixed.stage[0][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::SelectArg1);
	call.fixed.stage[0][StageAlphaArg1] = RetailShader::StageArgument::Texture;
	call.fixed.stage[0][StageAlphaArg2] = RetailShader::StageArgument::Diffuse;
	call.fixed.stage[0][StageTexcoordIndex] = 0u;
	call.fixed.stage[1][StageColorOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	call.fixed.stage[1][StageAlphaOp] = static_cast<std::uint32_t>(RetailShader::StageOperation::Disable);
	call.textures[0] = {atlas, sampler};
	call.blend.enabled = false;
	call.blend.writeMask = Render::ColorWriteAll;
	call.depthStencil.depthTest = false;
	call.depthStencil.depthWrite = false;
	call.raster.cull = Render::CullMode::None;
	call.label = "terrain atlas sample";

	if (!Draw_Fixed(call, error))
		return false;
	++FrameCounts.atlasSampleDraws;
	return true;
}
