#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <vector>

class W3DLayerRenderCache;
class W3DLayerTextures;

class W3DLayerShadows
{
public:
	W3DLayerShadows(Render::Device &device, W3DLayerTextures &textures, const W3DLayerRenderCache &cache);
	~W3DLayerShadows();
	W3DLayerShadows(const W3DLayerShadows &) = delete;
	W3DLayerShadows &operator=(const W3DLayerShadows &) = delete;

	void Begin_Frame();
	void Queue_Casters(std::span<const std::byte> vertices, std::span<const std::byte> indices,
		Render::IndexFormat format, const void *cutout);
	void Finish_Casters(unsigned size, const void *legacyTexture, const void *effectTexture);
	void Draw_Casters(unsigned frame);
	void Finish_Readback();
	static std::string Audit_Path(unsigned frame, const char *pathKind);

private:
	struct Batch
	{
		Render::VertexBufferBinding vertices;
		Render::BufferId indices;
		std::uint32_t indexOffset = 0;
		Render::IndexFormat indexFormat = Render::IndexFormat::UInt16;
		std::uint32_t indexCount = 0;
		Render::TextureId cutout;
	};

	bool Ensure_Targets();
	bool Prepare_Program(bool cutout, std::string &error);
	Render::TextureId Read_Receiver_Reference(const char *path);
	void Release_Targets();

	Render::Device &Device;
	W3DLayerTextures &Textures;
	const W3DLayerRenderCache &Cache;
	std::vector<Batch> Batches;
	std::array<const void *, 2> LegacyTextures{};
	std::array<Render::PipelineId, 2> Pipelines{};
	std::array<std::vector<std::uint8_t>, 2> PixelConstants;
	std::vector<std::uint8_t> ReadbackPixels;
	Render::TextureId Color;
	Render::TextureId Depth;
	Render::TextureId Reference;
	Render::TextureId Registered;
	Render::SamplerId CutoutSampler;
	Render::ReadbackId Readback;
	std::string ReadbackPath;
	unsigned ReadbackSize = 0;
	unsigned TargetSize = 0;
	unsigned PendingSize = 0;
	unsigned Refusals = 0;
};
