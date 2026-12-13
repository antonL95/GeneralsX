#include "W3DDevice/GameClient/LayerParticles.h"
#include "W3DDevice/GameClient/LayerBuiltinSpirv.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Render
{
namespace
{

struct ParticleVertexUniforms
{
	ParticleView view;
	std::array<float, 4> geometry;
};

static_assert(sizeof(ParticleVertexUniforms) == 12 * 16);

bool Same_Targets(const TargetFormats &a, const TargetFormats &b)
{
	return a.samples == b.samples && a.depth == b.depth && a.colorCount == b.colorCount &&
		std::equal(a.color, a.color + a.colorCount, b.color);
}

ShaderId Create_Particle_Shader(Device &device, ShaderStage stage, std::span<const std::uint32_t> words, std::string &error)
{
	ShaderDesc desc;
	desc.stage = stage;
	desc.spirv = words.data();
	desc.spirvWords = words.size();
	desc.floatRegisters = stage == ShaderStage::Vertex ? sizeof(ParticleVertexUniforms) / 16 : 1;
	desc.textureSlotMask = stage == ShaderStage::Vertex ? 3u : 1u;
	desc.label = stage == ShaderStage::Vertex ? "particle vertex" : "particle pixel";
	return device.Create_Shader(desc, &error);
}

TextureId Create_Single_Texel(Device &device, PixelFormat format, const void *value, const char *label)
{
	const TextureId texture = device.Create_Texture({.format = format, .label = label});
	if (texture)
		device.Upload_Texture(texture, {.width = 1, .height = 1}, value, 4, 0);
	return texture;
}

ColorTargetBlend Particle_Blend(ParticleBlend blend)
{
	ColorTargetBlend state;
	switch (blend)
	{
	case ParticleBlend::Additive:
		state.enabled = true;
		state.destinationColor = state.destinationAlpha = BlendFactor::One;
		break;
	case ParticleBlend::Alpha:
		state.enabled = true;
		state.sourceColor = state.sourceAlpha = BlendFactor::SourceAlpha;
		state.destinationColor = state.destinationAlpha = BlendFactor::InverseSourceAlpha;
		break;
	case ParticleBlend::AlphaTest:
		break;
	case ParticleBlend::Multiply:
		state.enabled = true;
		state.sourceColor = state.sourceAlpha = BlendFactor::Zero;
		state.destinationColor = BlendFactor::SourceColor;
		state.destinationAlpha = BlendFactor::SourceAlpha;
		break;
	}
	return state;
}

bool Bind_Uniforms(Device &device, ShaderStage stage, const void *data, std::uint32_t bytes)
{
	const auto allocation = device.Allocate_Transient(BufferUsage::Uniform, bytes);
	if (!allocation)
		return false;
	std::memcpy(allocation.cpu, data, bytes);
	device.Set_Uniforms(stage, {allocation.buffer, allocation.offset, bytes});
	return true;
}

}

float Particle_View_Depth(const ParticleView &view, BillboardGroundClip::Vec3 position)
{
	const auto &row = view.viewRows[2];
	const float depth = row[0] * position.x + row[1] * position.y + row[2] * position.z + row[3];
	return std::isfinite(depth) ? depth : 0.0f;
}

LayerParticles::LayerParticles(Device &device)
	: device(device)
{}

LayerParticles::~LayerParticles()
{
	for (const TextureId texture : {groundTexture, borderTexture, emptyHeight, white})
		if (texture)
			device.Release_Texture(texture);
	if (vertex)
		device.Release_Shader(vertex);
	if (pixel)
		device.Release_Shader(pixel);
}

void LayerParticles::Prewarm(const TargetFormats &targetFormats)
{
	std::string error;
	if (!Prepare_Resources(error))
		return;
	if (!Same_Targets(formats, targetFormats))
	{
		pipelines = {};
		formats = targetFormats;
	}
	for (const ParticleBlend blend : {ParticleBlend::Additive, ParticleBlend::Alpha, ParticleBlend::AlphaTest, ParticleBlend::Multiply})
		Pipeline(blend, error);
}

void LayerParticles::Begin(const ParticleView &nextView, const TargetFormats &nextFormats, Viewport nextViewport,
	ScissorRect nextScissor)
{
	view = nextView;
	if (!Same_Targets(formats, nextFormats))
		pipelines = {};
	formats = nextFormats;
	viewport = nextViewport;
	scissor = nextScissor;
	records.clear();
	batches.clear();
	storage = {};
	motionStorage = {};
}

TextureId LayerParticles::Upload_Heights(const ParticleHeightTexture &source)
{
	const auto texture = device.Create_Texture({.format = PixelFormat::R32Float, .width = source.width,
		.height = source.height, .label = "particle ground height"});
	if (texture)
		device.Upload_Texture(texture, {.width = source.width, .height = source.height}, source.texels.data(),
			source.width * sizeof(float), 0);
	return texture;
}

bool LayerParticles::Set_Height_Samples(std::shared_ptr<const ParticleHeightSamples> samples)
{
	if (samples == heightSamples)
		return true;
	const bool hasGround = samples && !samples->terrain.texels.empty();
	const bool hasBorder = samples && !samples->border.texels.empty();
	const TextureId nextGround = hasGround ? Upload_Heights(samples->terrain) : TextureId{};
	if (hasGround && !nextGround)
		return false;
	const TextureId nextBorder = hasBorder ? Upload_Heights(samples->border) : TextureId{};
	if (hasBorder && !nextBorder)
	{
		if (nextGround)
			device.Release_Texture(nextGround);
		return false;
	}
	if (groundTexture)
		device.Release_Texture(groundTexture);
	if (borderTexture)
		device.Release_Texture(borderTexture);
	groundTexture = nextGround;
	borderTexture = nextBorder;
	heightParams = samples ? std::array<float, 4>{0.0f, static_cast<float>(samples->borderSize),
		samples->heightScale, samples->inverseCellSize} : std::array<float, 4>{};
	heightSamples = std::move(samples);
	return true;
}

std::uint32_t LayerParticles::Add(std::span<const ParticleRecord> next, const ParticleBatchDesc &desc)
{
	const auto first = static_cast<std::uint32_t>(records.size());
	const auto index = static_cast<std::uint32_t>(batches.size());
	records.insert(records.end(), next.begin(), next.end());
	if (desc.sorted && desc.blend == ParticleBlend::Alpha)
	{
		const auto depth = [&](const ParticleRecord &record) {
			return Particle_View_Depth(view, {record.position[0], record.position[1], record.position[2]});
		};
		std::stable_sort(records.begin() + first, records.end(), [&](const ParticleRecord &a, const ParticleRecord &b) {
			return depth(a) < depth(b);
		});
	}
	batches.push_back({desc, first, static_cast<std::uint32_t>(next.size())});
	return index;
}

bool LayerParticles::Prepare_Resources(std::string &error)
{
	if (!vertex)
		vertex = Create_Particle_Shader(device, ShaderStage::Vertex, RetailFX::BuiltinSpirv::LayerParticlesVert, error);
	if (!vertex)
		return false;
	if (!pixel)
		pixel = Create_Particle_Shader(device, ShaderStage::Pixel, RetailFX::BuiltinSpirv::LayerParticlesFrag, error);
	if (!pixel)
		return false;
	if (!emptyHeight)
	{
		constexpr float zero = 0.0f;
		emptyHeight = Create_Single_Texel(device, PixelFormat::R32Float, &zero, "empty particle height");
	}
	if (!white)
	{
		constexpr std::uint32_t whitePixel = 0xffffffffu;
		white = Create_Single_Texel(device, PixelFormat::RGBA8, &whitePixel, "white particle");
	}
	if (!heightSampler)
	{
		SamplerDesc desc;
		desc.addressU = desc.addressV = AddressMode::Clamp;
		desc.minFilter = desc.magFilter = Filter::Nearest;
		desc.mipFilter = MipFilter::None;
		heightSampler = device.Create_Sampler(desc);
	}
	if (!imageSampler)
		imageSampler = device.Create_Sampler({});
	if (emptyHeight && white && heightSampler && imageSampler)
		return true;
	error = "particle sampler or texture allocation failed";
	return false;
}

bool LayerParticles::Upload(std::string &error)
{
	if (records.empty())
		return true;
	if (!Prepare_Resources(error))
		return false;
	const auto bytes = static_cast<std::uint32_t>(records.size() * sizeof(ParticleRecord));
	const auto allocation = device.Allocate_Transient(BufferUsage::Storage, bytes);
	if (!allocation)
	{
		error = "particle record allocation failed";
		return false;
	}
	std::memcpy(allocation.cpu, records.data(), bytes);
	storage = {allocation.buffer, allocation.offset, bytes};
	return true;
}

PipelineId LayerParticles::Pipeline(ParticleBlend blend, std::string &error)
{
	auto &pipeline = pipelines[static_cast<std::size_t>(blend)];
	if (!pipeline)
	{
		PipelineDesc desc;
		desc.vertexShader = vertex;
		desc.pixelShader = pixel;
		desc.raster.cull = CullMode::None;
		desc.targets = formats;
		desc.depthStencil.depthTest = formats.depth != PixelFormat::Undefined;
		desc.depthStencil.depthWrite = desc.depthStencil.depthTest && blend == ParticleBlend::AlphaTest;
		desc.depthStencil.depthCompare = CompareFunction::LessEqual;
		desc.blend[0] = Particle_Blend(blend);
		desc.label = "particles";
		pipeline = device.Create_Pipeline(desc, &error);
	}
	return pipeline;
}

bool LayerParticles::Draw(std::uint32_t index, std::string &error)
{
	const auto &batch = batches[index];
	if (!batch.count)
		return true;
	const auto pipeline = Pipeline(batch.blend, error);
	if (!pipeline)
		return false;
	const bool groundFade = batch.groundFade && groundTexture;
	const bool isFlat = batch.facing == ParticleFacing::Flat;
	ParticleVertexUniforms vertexUniforms{view, heightParams};
	vertexUniforms.geometry[0] = groundFade ? 2.0f : isFlat ? 1.0f : 0.0f;
	constexpr float spriteAlphaReference = 0x60;
	const std::array<float, 4> pixelUniforms{batch.blend == ParticleBlend::AlphaTest ? spriteAlphaReference : -1.0f,
		batch.texture ? 1.0f : 0.0f, 0.0f, 0.0f};
	const auto terrain = groundFade ? groundTexture : emptyHeight;
	const std::array<TextureBinding, 2> heights{{{terrain, heightSampler},
		{groundFade && borderTexture ? borderTexture : terrain, heightSampler}}};
	const TextureBinding image{batch.texture ? batch.texture : white, batch.sampler ? batch.sampler : imageSampler};
	device.Set_Pipeline(pipeline);
	device.Set_Viewport(viewport);
	device.Set_Scissor(scissor);
	device.Set_Storage(ShaderStage::Vertex, InstanceStorageSlot, storage);
	device.Set_Storage(ShaderStage::Vertex, PaletteStorageSlot, motionStorage.buffer ? motionStorage : storage);
	if (!Bind_Uniforms(device, ShaderStage::Vertex, &vertexUniforms, sizeof(vertexUniforms)) ||
		!Bind_Uniforms(device, ShaderStage::Pixel, pixelUniforms.data(), sizeof(pixelUniforms)) ||
		!device.Set_Textures(ShaderStage::Vertex, 0, heights.data(), heights.size()) ||
		!device.Set_Textures(ShaderStage::Pixel, 0, &image, 1))
	{
		error = "particle draw binding failed";
		return false;
	}
	constexpr std::uint32_t groundSlotCount = 2 * GroundFanSlotsPerBand;
	device.Draw({groundFade ? groundSlotCount : 6u, 0, batch.count, batch.first});
	return true;
}

}
