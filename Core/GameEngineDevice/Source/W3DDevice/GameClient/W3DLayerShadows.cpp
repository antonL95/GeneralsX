#include "W3DDevice/GameClient/W3DLayerShadows.h"

#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "RetailShader/HandWritten.h"
#include "WW3D2/RenderSkinGeometry.h"
#include "WW3D2/htree.h"
#include "WW3D2/renderstats.h"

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

Render::UniformBinding Upload_Uniforms(Render::Device &device, std::span<const std::byte> data)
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
	: Device(device), Textures(textures), Cache(cache), Meshes(device), Palettes(device)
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
	ActiveBatches = 0;
	InstanceCount = 0;
	BatchesByKey.clear();
	Meshes.Begin_Frame();
	Palettes.Begin_Frame(Device.Frame_Index());
	PendingSize = 0;
	Refusals = 0;
	DynamicCasters = 0;
}

std::size_t W3DLayerShadows::BatchHash::operator()(const BatchKey &key) const
{
	return RenderStats::combine(key.vertices, std::hash<const void *>{}(key.cutout));
}

void W3DLayerShadows::Queue_Caster(const MeshModelClass &model, const HTreeClass *tree, const Matrix3D &world,
	const void *cutout)
{
	const auto *mesh = Meshes.Find(model);
	if (!mesh || (mesh->skin && (!tree || tree->Num_Pivots() <= 0 ||
		mesh->highestBone >= static_cast<std::uint32_t>(tree->Num_Pivots()))))
	{
		++Refusals;
		return;
	}
	RetailShadowLayer::ShadowInstance instance;
	if (mesh->skin)
	{
		const auto palette = Palettes.Add(*tree);
		if (!palette)
		{
			++Refusals;
			return;
		}
		instance.palette = *palette;
		instance.skinned = 1;
	}
	else
		for (int row = 0; row < 3; ++row)
			std::memcpy(instance.world + row * 4, &world[row][0], 4 * sizeof(float));

	const auto [entry, inserted] = BatchesByKey.try_emplace({mesh->vertices.value, cutout}, ActiveBatches);
	if (inserted)
	{
		const auto texture = cutout ? Textures.Bind(cutout) : Render::TextureId{};
		if (cutout && !texture)
		{
			BatchesByKey.erase(entry);
			++Refusals;
			return;
		}
		if (ActiveBatches == Batches.size())
			Batches.emplace_back();
		auto &batch = Batches[ActiveBatches++];
		batch.mesh = *mesh;
		batch.cutout = texture;
		batch.instances.clear();
	}
	Batches[entry->second].instances.push_back(instance);
	++InstanceCount;
}

void W3DLayerShadows::Refuse_Dynamic_Caster()
{
	++DynamicCasters;
}

void W3DLayerShadows::Finish_Casters(unsigned size, const RetailShadowLayer::ShadowProjection &projection,
	const void *texture, const void *effectTexture)
{
	PendingSize = size;
	Projection = projection;
	LegacyTextures = {texture, effectTexture};
}

void W3DLayerShadows::Release_Targets()
{
	if (Color)
		Device.Release_Texture(Color);
	if (Depth)
		Device.Release_Texture(Depth);
	Color = {};
	Depth = {};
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

bool W3DLayerShadows::Prepare_Program(bool skinned, bool cutout, std::string &error)
{
	auto &program = Pipelines[skinned][cutout];
	if (program)
		return true;
	const auto mode = cutout ? RetailShadowLayer::TerrainShadowMapMode::Cutout : RetailShadowLayer::TerrainShadowMapMode::Opaque;
	const auto hash = RetailShadowLayer::Shadow_Caster_Pixel_Hash(mode);
	RetailShader::Options options;
	options.spirvWriter = RetailShader::SpirvWriter::Own;
	const auto vertex = RetailShader::shadowCasterVertex(skinned, cutout, error, options);
	if (!vertex)
		return false;
	const auto pixel = RetailShader::handWrittenShader(hash, error, options);
	if (!pixel)
		return false;
	Render::TargetFormats formats;
	formats.color[0] = Render::PixelFormat::R32Float;
	formats.colorCount = 1;
	formats.depth = Device.Caps().depth24Stencil8 ?
		Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
	auto pipeline = RetailShadowLayer::Shadow_Caster_Pipeline(formats, mode);
	pipeline.vertexShader = Cache.Shader(Render::ShaderStage::Vertex, RetailShader::glslTextHash(vertex->text), *vertex,
		pipeline.label, &error);
	pipeline.pixelShader = Cache.Shader(Render::ShaderStage::Pixel, hash, *pixel, pipeline.label, &error);
	pipeline.vertexLayout = Cache.Layout(RetailShadowLayer::Static_Shadow_Caster_Layout(skinned, cutout));
	if (!pipeline.vertexShader || !pipeline.pixelShader || !pipeline.vertexLayout)
		return false;
	program = Cache.Pipeline(pipeline, &error);
	if (!program)
		return false;
	PixelConstants[cutout] = RetailShadowLayer::Pack_Shadow_Caster_Pixel_Constants(*pixel, true, cutout);
	return true;
}

void W3DLayerShadows::Prewarm()
{
	std::string error;
	for (const bool skinned : {false, true})
		for (const bool cutout : {false, true})
			Prepare_Program(skinned, cutout, error);
}

void W3DLayerShadows::Prewarm_Mesh(const MeshModelClass &model)
{
	(void)Meshes.Find(model);
}

void W3DLayerShadows::Draw_Casters(unsigned frame)
{
	if (!PendingSize)
		return;
	const auto start = std::chrono::steady_clock::now();
	std::string error;
	if (!Ensure_Targets())
	{
		std::fprintf(stderr, "Layer shadow caster target setup failed at frame %u\n", frame);
		return;
	}
	const auto batches = std::span(Batches).first(ActiveBatches);
	std::array<bool, 2> modes{};
	bool skinned = false;
	for (const auto &batch : batches)
	{
		const bool usesSkin = bool(batch.mesh.skin);
		const bool cutout = bool(batch.cutout);
		modes[cutout] = true;
		skinned |= usesSkin;
		if (!Prepare_Program(usesSkin, cutout, error))
		{
			std::fprintf(stderr, "Layer shadow caster setup failed at frame %u: %s\n", frame, error.c_str());
			return;
		}
	}
	Render::StorageBinding instances, palettes;
	Render::UniformBinding vertexUniforms;
	std::array<Render::UniformBinding, 2> pixelUniforms;
	if (!batches.empty())
	{
		const auto instanceBytes = std::uint64_t(InstanceCount) * sizeof(RetailShadowLayer::ShadowInstance);
		const auto records = instanceBytes <= UINT32_MAX ?
			Device.Allocate_Transient(Render::BufferUsage::Storage, static_cast<std::uint32_t>(instanceBytes)) :
			Render::TransientAllocation{};
		if (!records)
		{
			std::fprintf(stderr, "Layer shadow caster instance upload failed at frame %u\n", frame);
			return;
		}
		instances = {records.buffer, records.offset, static_cast<std::uint32_t>(instanceBytes)};
		auto *destination = static_cast<std::byte *>(records.cpu);
		for (const auto &batch : batches)
		{
			const auto data = std::as_bytes(std::span(batch.instances));
			std::memcpy(destination, data.data(), data.size());
			destination += data.size();
		}
		if (skinned)
			palettes = Palettes.Binding();
		if (modes[1] && !CutoutSampler)
			CutoutSampler = Device.Create_Sampler(RetailShadowLayer::Shadow_Caster_Cutout_Sampler());
		vertexUniforms = Upload_Uniforms(Device, std::as_bytes(std::span(&Projection, 1)));
		for (std::size_t mode = 0; mode < modes.size(); ++mode)
			if (modes[mode])
				pixelUniforms[mode] = Upload_Uniforms(Device, std::as_bytes(std::span(PixelConstants[mode])));
		if (!vertexUniforms.buffer || (skinned && !palettes.buffer) || (modes[0] && !pixelUniforms[0].buffer) ||
			(modes[1] && (!pixelUniforms[1].buffer || !CutoutSampler)))
		{
			std::fprintf(stderr, "Layer shadow caster bindings failed at frame %u\n", frame);
			return;
		}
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
	if (!batches.empty())
	{
		Device.Set_Uniforms(Render::ShaderStage::Vertex, vertexUniforms);
		Device.Set_Storage(Render::ShaderStage::Vertex, Render::InstanceStorageSlot, instances);
		if (skinned)
			Device.Set_Storage(Render::ShaderStage::Vertex, Render::PaletteStorageSlot, palettes);
	}
	std::array<unsigned, 2> draws{};
	std::array<unsigned, 2> triangles{};
	std::uint32_t firstInstance = 0;
	for (const auto &batch : batches)
	{
		const bool cutout = bool(batch.cutout);
		const bool usesSkin = bool(batch.mesh.skin);
		const auto count = static_cast<std::uint32_t>(batch.instances.size());
		const Render::DrawIndexedArguments args{batch.mesh.indexCount, 0, 0, count, firstInstance};
		firstInstance += count;
		Device.Set_Pipeline(Pipelines[usesSkin][cutout]);
		const Render::VertexBufferBinding vertices[]{{batch.mesh.vertices, 0}, {batch.mesh.skin, 0}};
		Device.Set_Vertex_Buffers(0, vertices, usesSkin ? 2 : 1);
		Device.Set_Index_Buffer(batch.mesh.indices, 0, batch.mesh.format);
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
		if (Device.Try_Draw_Indexed(args))
		{
			++draws[cutout];
			triangles[cutout] += batch.mesh.indexCount / 3 * count;
		}
		else
			Refusals += count;
	}
	Device.End_Pass();
	Registered = Color;
	for (const void *texture : LegacyTextures)
		if (texture)
			Textures.Register_External(texture, Registered);

	const auto path = Audit_Path(frame, "layer");
	if (!path.empty() || Refusals || DynamicCasters)
		std::fprintf(stderr, "TEST layer-shadow-casters frame=%u size=%u opaque=%u cutout=%u opaque_triangles=%u cutout_triangles=%u instances=%u dynamic=%u refused=%u\n",
			frame, TargetSize, draws[0], draws[1], triangles[0], triangles[1], InstanceCount, DynamicCasters, Refusals);
	auto &stats = RenderStats::instance();
	RenderStats::add(stats.shadowInstances, InstanceCount);
	RenderStats::add(stats.shadowDraws, draws[0] + draws[1]);
	RenderStats::add(stats.shadowDynamic, DynamicCasters);
	RenderStats::add(stats.shadowRefusals, Refusals);
	RenderStats::add(stats.shadowNanoseconds,
		std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
	if (!path.empty())
	{
		Render::TextureRegion region;
		region.width = region.height = TargetSize;
		Readback = Device.Read_Texture(Color, region);
		ReadbackSize = TargetSize;
		ReadbackPath = path;
	}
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
