#include "W3DDevice/GameClient/W3DLayerShadows.h"

#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "RetailShader/HandWritten.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>

namespace
{
bool Audit_Frame_Selected(unsigned frame)
{
	const char *selection = std::getenv("GENERALSX_SHADOW_MAP_AUDIT_FRAME");
	if (!selection || !*selection)
		return false;
	char *end = nullptr;
	const auto wanted = std::strtoul(selection, &end, 10);
	return !*end && wanted == frame;
}

Render::UniformBinding Upload_Uniforms(Render::Device &device, const std::vector<std::uint8_t> &data)
{
	const auto size = static_cast<std::uint32_t>(data.size());
	const auto upload = device.Allocate_Transient(Render::BufferUsage::Uniform, size);
	if (!upload)
		return {};
	std::memcpy(upload.cpu, data.data(), size);
	return {upload.buffer, upload.offset, size};
}
}

W3DLayerShadows::W3DLayerShadows(Render::Device &device, W3DLayerTextures &textures, const W3DLayerRenderCache &cache)
	: Device(device), Textures(textures), Cache(cache)
{
}

W3DLayerShadows::~W3DLayerShadows()
{
	Begin_Frame();
	Release_Targets();
}

void W3DLayerShadows::Begin_Frame()
{
	for (const void *texture : LegacyTextures)
		Textures.Unregister_External(texture, Registered);
	Registered = {};
	LegacyTextures = {};
	Batches.clear();
	PendingSize = 0;
	Refusals = 0;
}

void W3DLayerShadows::Queue_Casters(std::span<const std::byte> vertices, std::span<const std::byte> indices,
	Render::IndexFormat format, const void *cutout)
{
	if (vertices.empty() || indices.empty())
		return;
	const auto texture = cutout ? Textures.Bind(cutout) : Render::TextureId{};
	if (cutout && !texture)
	{
		++Refusals;
		return;
	}
	const auto vb = Device.Allocate_Transient(Render::BufferUsage::Vertex, static_cast<std::uint32_t>(vertices.size()));
	const auto ib = Device.Allocate_Transient(Render::BufferUsage::Index, static_cast<std::uint32_t>(indices.size()));
	if (!vb || !ib)
	{
		++Refusals;
		return;
	}
	std::memcpy(vb.cpu, vertices.data(), vertices.size());
	std::memcpy(ib.cpu, indices.data(), indices.size());
	const std::uint32_t count = static_cast<std::uint32_t>(indices.size() /
		(format == Render::IndexFormat::UInt32 ? sizeof(std::uint32_t) : sizeof(std::uint16_t)));
	Batches.push_back({{vb.buffer, vb.offset}, ib.buffer, ib.offset, format, count, texture});
}

void W3DLayerShadows::Finish_Casters(unsigned size, const void *texture, const void *effectTexture)
{
	PendingSize = size;
	LegacyTextures = {texture, effectTexture};
}

void W3DLayerShadows::Release_Targets()
{
	if (Color)
		Device.Release_Texture(Color);
	if (Depth)
		Device.Release_Texture(Depth);
	if (Reference)
		Device.Release_Texture(Reference);
	Color = {};
	Depth = {};
	Reference = {};
	TargetSize = 0;
}

bool W3DLayerShadows::Ensure_Targets()
{
	if (TargetSize == PendingSize)
		return true;
	Release_Targets();
	Render::TextureDesc desc;
	desc.width = desc.height = PendingSize;
	desc.format = Render::PixelFormat::R32Float;
	desc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled | Render::TextureUsage::CopySource;
	desc.label = "terrain shadow depth map";
	Color = Device.Create_Texture(desc);
	desc.format = Device.Caps().depth24Stencil8 ?
		Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
	desc.usage = Render::TextureUsage::DepthTarget;
	desc.label = "terrain shadow depth test";
	Depth = Device.Create_Texture(desc);
	if (!Color || !Depth)
	{
		Release_Targets();
		return false;
	}
	TargetSize = PendingSize;
	return true;
}

bool W3DLayerShadows::Prepare_Program(bool cutout, std::string &error)
{
	if (Pipelines[cutout])
		return true;
	const auto mode = cutout ? RetailShadowLayer::TerrainShadowMapMode::Cutout : RetailShadowLayer::TerrainShadowMapMode::Opaque;
	const auto vertex = Cache.Fixed_Vertex(RetailShadowLayer::Shadow_Caster_Vertex_Key(), error);
	if (!vertex)
		return false;
	const auto hash = RetailShadowLayer::Shadow_Caster_Pixel_Hash(mode);
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto pixel = RetailShader::handWrittenShader(hash, error, options);
	if (!pixel)
		return false;
	Render::TargetFormats formats;
	formats.color[0] = Render::PixelFormat::R32Float;
	formats.colorCount = 1;
	formats.depth = Device.Caps().depth24Stencil8 ?
		Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
	auto pipeline = RetailShadowLayer::Shadow_Caster_Pipeline(formats, mode);
	pipeline.vertexShader = vertex.id;
	pipeline.pixelShader = Cache.Shader(Render::ShaderStage::Pixel, hash, *pixel, pipeline.label, &error);
	pipeline.vertexLayout = Cache.Fvf_Layout(RetailShadowLayer::ShadowCasterFvf);
	if (!pipeline.pixelShader || !pipeline.vertexLayout)
		return false;
	Pipelines[cutout] = Cache.Pipeline(pipeline, &error);
	if (!Pipelines[cutout])
		return false;
	PixelConstants[cutout] = RetailShadowLayer::Pack_Shadow_Caster_Pixel_Constants(*pixel, true, cutout);
	return true;
}

void W3DLayerShadows::Draw_Casters(unsigned frame)
{
	if (!PendingSize)
		return;
	std::string error;
	if (!Ensure_Targets() || !Prepare_Program(false, error) || !Prepare_Program(true, error))
	{
		std::fprintf(stderr, "Layer shadow caster setup failed at frame %u: %s\n", frame, error.c_str());
		return;
	}
	if (!CutoutSampler)
		CutoutSampler = Device.Create_Sampler(RetailShadowLayer::Shadow_Caster_Cutout_Sampler());
	const auto vertex = Cache.Fixed_Vertex(RetailShadowLayer::Shadow_Caster_Vertex_Key(), error);
	if (!vertex)
		return;
	const auto vertexUniforms = Upload_Uniforms(Device, RetailShadowLayer::Build_Shadow_Caster_Vertex_Constants(
		float(TargetSize), float(TargetSize)).pack(RetailShader::uniformLayout(*vertex.layout)));
	std::array<Render::UniformBinding, 2> pixelUniforms;
	for (std::size_t mode = 0; mode < Pipelines.size(); ++mode)
		pixelUniforms[mode] = Upload_Uniforms(Device, PixelConstants[mode]);
	if (!vertexUniforms.buffer || !pixelUniforms[0].buffer || !pixelUniforms[1].buffer || !CutoutSampler)
	{
		std::fprintf(stderr, "Layer shadow caster bindings failed at frame %u\n", frame);
		return;
	}

	Device.Flush_Uploads();
	Render::PassDesc pass;
	pass.label = "terrain-shadow-map";
	pass.colorCount = 1;
	pass.color[0].texture = Color;
	pass.color[0].load = Render::LoadAction::Clear;
	pass.color[0].clearColor[0] = 1.0f;
	pass.color[0].clearColor[3] = 1.0f;
	pass.depth.texture = Depth;
	pass.depth.depthLoad = Render::LoadAction::Clear;
	pass.depth.depthStore = Render::StoreAction::DontCare;
	pass.depth.stencilLoad = Render::LoadAction::DontCare;
	pass.depth.stencilStore = Render::StoreAction::DontCare;
	Device.Begin_Pass(pass);
	Device.Set_Viewport({0, 0, float(TargetSize), float(TargetSize), 0, 1});
	Device.Set_Scissor({0, 0, TargetSize, TargetSize});
	Device.Set_Depth_Bias({});
	Device.Set_Uniforms(Render::ShaderStage::Vertex, vertexUniforms);
	std::array<unsigned, 2> draws{};
	std::array<unsigned, 2> triangles{};
	for (const auto &batch : Batches)
	{
		const bool cutout = bool(batch.cutout);
		Device.Set_Pipeline(Pipelines[cutout]);
		Device.Set_Vertex_Buffers(0, &batch.vertices, 1);
		Device.Set_Index_Buffer(batch.indices, batch.indexOffset, batch.indexFormat);
		Device.Set_Uniforms(Render::ShaderStage::Pixel, pixelUniforms[cutout]);
		if (cutout)
		{
			const Render::TextureBinding texture{batch.cutout, CutoutSampler};
			if (!Device.Set_Textures(Render::ShaderStage::Pixel, 1, &texture, 1))
			{
				++Refusals;
				continue;
			}
		}
		Device.Draw_Indexed({batch.indexCount});
		++draws[cutout];
		triangles[cutout] += batch.indexCount / 3;
	}
	Device.End_Pass();
	const char *referencePath = std::getenv("GENERALSX_TEST_LAYER_SHADOW_RECEIVER_MAP");
	if (referencePath && *referencePath && Audit_Frame_Selected(frame))
	{
		Registered = Read_Receiver_Reference(referencePath);
		std::fprintf(stderr, "TEST layer-shadow-receiver-map frame=%u source=reference bound=%d\n",
			frame, bool(Registered));
	}
	else if (!Refusals)
		Registered = Color;
	if (Registered)
		for (const void *texture : LegacyTextures)
			Textures.Register_External(texture, Registered);

	const auto path = Audit_Path(frame, "layer");
	if (!path.empty() || Refusals)
		std::fprintf(stderr, "TEST layer-shadow-casters frame=%u size=%u opaque=%u cutout=%u opaque_triangles=%u cutout_triangles=%u refused=%u\n",
			frame, TargetSize, draws[0], draws[1], triangles[0], triangles[1], Refusals);
	if (!path.empty())
	{
		Render::TextureRegion region;
		region.width = region.height = TargetSize;
		Readback = Device.Read_Texture(Color, region);
		ReadbackSize = TargetSize;
		ReadbackPath = path;
	}
}

Render::TextureId W3DLayerShadows::Read_Receiver_Reference(const char *path)
{
	std::vector<float> depths(static_cast<std::size_t>(TargetSize) * TargetSize);
	std::FILE *file = std::fopen(path, "rb");
	if (!file)
		return {};
	const bool read = std::fread(depths.data(), sizeof(float), depths.size(), file) == depths.size() &&
		std::fgetc(file) == EOF && std::ferror(file) == 0;
	std::fclose(file);
	if (!read)
		return {};

	if (!Reference)
	{
		Render::TextureDesc desc;
		desc.width = desc.height = TargetSize;
		desc.format = Render::PixelFormat::R32Float;
		desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopyDestination;
		desc.label = "terrain shadow receiver reference";
		Reference = Device.Create_Texture(desc);
	}
	if (Reference)
	{
		Render::TextureRegion region;
		region.width = region.height = TargetSize;
		Device.Upload_Texture(Reference, region, depths.data(), TargetSize * sizeof(float),
			static_cast<std::uint32_t>(depths.size() * sizeof(float)));
		Device.Flush_Uploads();
	}
	return Reference;
}

std::string W3DLayerShadows::Audit_Path(unsigned frame, const char *pathKind)
{
	const char *directory = std::getenv("GENERALSX_SHADOW_MAP_AUDIT_DIR");
	if (!directory || !*directory || !Audit_Frame_Selected(frame))
		return {};
	return std::string(directory) + "/shadow-" + std::to_string(frame) + "-" + pathKind + ".r32f";
}

void W3DLayerShadows::Finish_Readback()
{
	if (ReadbackPath.empty())
		return;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (Readback && !Device.Readback_Ready(Readback) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	const auto rowBytes = static_cast<std::uint32_t>(ReadbackSize * sizeof(float));
	ReadbackPixels.resize(static_cast<std::size_t>(rowBytes) * ReadbackSize);
	bool wrote = false;
	if (Readback && Device.Take_Readback(Readback, ReadbackPixels.data(), rowBytes))
	{
		if (std::FILE *file = std::fopen(ReadbackPath.c_str(), "wb"))
		{
			wrote = std::fwrite(ReadbackPixels.data(), 1, ReadbackPixels.size(), file) == ReadbackPixels.size();
			wrote = std::fclose(file) == 0 && wrote;
		}
	}
	std::fprintf(stderr, "TEST layer-shadow-readback path=%s size=%u written=%d\n", ReadbackPath.c_str(), ReadbackSize, wrote);
	Readback = {};
	ReadbackPath.clear();
}
