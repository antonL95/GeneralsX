#pragma once

#include "W3DDevice/GameClient/RetailShadowLayerSpec.h"
#include "WW3D2/RenderBonePalettes.h"
#include "WW3D2/RenderStaticMeshes.h"

#include <array>
#include <string>
#include <unordered_map>
#include <vector>

class Matrix3D;
class W3DLayerRenderCache;
class W3DLayerTextures;

class W3DLayerShadows
{
public:
	W3DLayerShadows(Render::Device &device, W3DLayerTextures &textures, const W3DLayerRenderCache &cache);
	~W3DLayerShadows();
	W3DLayerShadows(const W3DLayerShadows &) = delete;
	W3DLayerShadows &operator=(const W3DLayerShadows &) = delete;

	void Prewarm();
	void Prewarm_Mesh(const MeshModelClass &model);
	void Begin_Frame();
	Render::BonePalettes &Palette_Cache() { return Palettes; }
	void Queue_Caster(const MeshModelClass &model, const HTreeClass *tree, const Matrix3D &world, const void *cutout);
	void Refuse_Dynamic_Caster();
	void Finish_Casters(unsigned size, const RetailShadowLayer::ShadowProjection &projection,
		const void *legacyTexture, const void *effectTexture);
	void Draw_Casters(unsigned frame);
	void Finish_Readback();
	static std::string Audit_Path(unsigned frame, const char *pathKind);

private:
	struct Batch
	{
		Render::StaticMesh mesh;
		Render::TextureId cutout;
		std::vector<RetailShadowLayer::ShadowInstance> instances;
	};

	struct BatchKey
	{
		std::uint32_t vertices;
		const void *cutout;
		bool operator==(const BatchKey &) const = default;
	};

	struct BatchHash
	{
		std::size_t operator()(const BatchKey &key) const;
	};

	bool Ensure_Targets();
	bool Prepare_Program(bool skinned, bool cutout, std::string &error);
	void Release_Targets();

	Render::Device &Device;
	W3DLayerTextures &Textures;
	const W3DLayerRenderCache &Cache;
	Render::StaticMeshes Meshes;
	Render::BonePalettes Palettes;
	std::vector<Batch> Batches;
	std::unordered_map<BatchKey, std::size_t, BatchHash> BatchesByKey;
	std::size_t ActiveBatches = 0;
	std::uint32_t InstanceCount = 0;
	RetailShadowLayer::ShadowProjection Projection;
	std::array<const void *, 2> LegacyTextures{};
	std::array<std::array<Render::PipelineId, 2>, 2> Pipelines{};
	std::array<std::vector<std::uint8_t>, 2> PixelConstants;
	std::vector<std::uint8_t> ReadbackPixels;
	Render::TextureId Color;
	Render::TextureId Depth;
	Render::TextureId Registered;
	Render::SamplerId CutoutSampler;
	Render::ReadbackId Readback;
	std::string ReadbackPath;
	unsigned ReadbackSize = 0;
	unsigned TargetSize = 0;
	unsigned PendingSize = 0;
	unsigned Refusals = 0;
	unsigned DynamicCasters = 0;
};
