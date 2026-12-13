#pragma once

#include "W3DDevice/GameClient/RetailEffectDraw.h"
#include "WW3D2/RenderDevice.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <span>
#include <string>

class BaseHeightMapRenderObjClass;
class CameraClass;
class DX8IndexBufferClass;
class DX8VertexBufferClass;
class RetailTerrainShadow;
class Matrix3D;
class SceneClass;
class ShaderClass;
class TextureClass;
class W3DLayerBuffers;
class W3DLayerRenderCache;
class W3DLayerTerrainDraw;
class W3DLayerTextures;
class W3DShroud;
class WorldHeightMap;
struct VertexFormatXYZDUV1;
struct VertexFormatXYZNDUV2;
struct W3DLayerTerrainCounts;
enum ShadowType : int;

struct W3DLayerRetailTerrainBlockSerials
{
	std::uint64_t baseSerial = 0;
	std::uint32_t baseIndexCount = 0;
	std::uint64_t blendSerial = 0;
	std::uint32_t blendIndexCount = 0;
};

struct W3DLayerRetailTerrainTextures
{
	TextureClass *base = nullptr;
	TextureClass *cloud = nullptr;
	TextureClass *macro = nullptr;
	TextureClass *thirdAtlas = nullptr;
	const void *shadowMap = nullptr;
};

struct W3DLayerRetailVegetationTextures
{
	TextureClass *base = nullptr;
	TextureClass *shroud = nullptr;
	TextureClass *cloud = nullptr;
};

class W3DLayerTerrainScene
{
public:
	struct CameraState
	{
		bool valid = false;
		Render::Viewport viewport;
		Render::ScissorRect scissor;
		float view[4][4] = {};
		float inverseView[4][4] = {};
		float projection[4][4] = {};
	};

	class ScopedCamera
	{
	public:
		ScopedCamera(W3DLayerTerrainScene *scene, CameraClass *camera);
		~ScopedCamera();
		ScopedCamera(const ScopedCamera &) = delete;
		ScopedCamera &operator=(const ScopedCamera &) = delete;

	private:
		W3DLayerTerrainScene *Scene = nullptr;
		CameraState Previous;
	};

	W3DLayerTerrainScene(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures,
		const W3DLayerRenderCache &cache);
	~W3DLayerTerrainScene();
	W3DLayerTerrainScene(const W3DLayerTerrainScene &) = delete;
	W3DLayerTerrainScene &operator=(const W3DLayerTerrainScene &) = delete;

	static W3DLayerTerrainScene *Active();
	static std::array<RetailFX::Register, 4> Fog_From_Scene(SceneClass *scene);
	static void Camera_Effect_Matrices(CameraClass &camera, float (&world)[4][4], float (&view)[4][4],
		float (&inverseView)[4][4], float (&projection)[4][4], float (&viewProjection)[4][4]);
	static void Write_Matrix_Registers(std::span<RetailFX::Register> values, const float (&matrix)[4][4]);

	void Begin(const Render::TargetFormats &formats, int width, int height, unsigned frame);
	void End(unsigned frame, bool reflection = false);
	void Prewarm_Map(BaseHeightMapRenderObjClass &terrain, unsigned frame);
	void Prewarm_Decals(const Render::TargetFormats &formats);
	void Reset_Map();

	bool Submit_Depth_Prepass(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
		const ShaderClass &shader);
	bool Submit_Shadow_Receiver(std::span<DX8VertexBufferClass *const> tiles, DX8IndexBufferClass *ib,
		unsigned indexCount, const RetailTerrainShadow &shadow, const ShaderClass &shader);
	bool Submit_Retail_Terrain(bool shadowPass, std::uint64_t quadIndexSerial,
		std::span<const W3DLayerRetailTerrainBlockSerials> blocks,
		std::span<const RetailFX::TerrainVertex> thirdVertices,
		std::span<const std::uint32_t> thirdIndices,
		const RetailFX::SetBinding &setBinding,
		const W3DLayerRetailTerrainTextures &textures);
	bool Submit_Retail_Vegetation(std::span<const RetailFX::VegetationVertex> vertices,
		std::span<const std::uint16_t> indices,
		const RetailFX::SetBinding &setBinding,
		const W3DLayerRetailVegetationTextures &textures,
		int batch = -1,
		std::uint64_t geometryRevision = 0,
		std::uint32_t dirtyVertexBegin = 0,
		std::uint32_t dirtyVertexEnd = 0);
	bool Submit_Shroud(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
		W3DShroud *shroud, const WorldHeightMap *map, bool alphaFogOfWar, const ShaderClass &shader);
	bool Submit_Shore(const VertexFormatXYZNDUV2 *vertices, unsigned vertexCount,
		const std::uint16_t *indices, unsigned indexCount, TextureClass *destAlphaTexture,
		const ShaderClass &shader);
	bool Submit_Blend3(const VertexFormatXYZNDUV2 *vertices, unsigned vertexCount,
		const std::uint16_t *indices, unsigned indexCount, TextureClass *baseTexture,
		TextureClass *noise1Texture, TextureClass *noise2Texture, const WorldHeightMap *map,
		const ShaderClass &shader);
	bool Submit_Road(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
		TextureClass *baseTexture, TextureClass *noise1Texture, TextureClass *noise2Texture,
		const WorldHeightMap *map, const ShaderClass &shader);
	bool Submit_Scorch(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, unsigned indexCount,
		TextureClass *scorchTexture, const ShaderClass &shader);
	void Record_Decal_Vertices(unsigned firstVertex, std::span<const std::byte> bytes);
	void Record_Decal_Indices(unsigned firstIndex, std::span<const std::uint16_t> indices);
	bool Submit_Projected_Decal(unsigned firstVertex, unsigned vertexCount, unsigned firstIndex,
		unsigned indexCount, TextureClass *texture, ShadowType type);
	Render::TransientAllocation Stage_Track_Vertices(const VertexFormatXYZDUV1 *vertices, unsigned vertexCount);
	bool Submit_Track(const Render::TransientAllocation &stagedVertices, DX8IndexBufferClass *ib,
		unsigned indexCount, int baseVertex, const Matrix3D &worldTransform,
		TextureClass *trackTexture, const ShaderClass &shader);

	const W3DLayerTerrainCounts &Counts() const;

private:
	struct Scratch;
	struct ResolvedGeometry
	{
		std::uint32_t fvf = 0;
		Render::BufferId vertexBuffer;
		std::uint32_t vertexOffset = 0;
		Render::BufferId indexBuffer;
		std::uint32_t indexOffset = 0;
		std::uint32_t firstIndex = 0;
		std::int32_t baseVertex = 0;
	};

	void Apply_Camera_State(const CameraState &state);
	bool Build_Camera_State(CameraClass &camera, CameraState &out) const;
	void Ensure_Effects_Loaded();
	bool Read_Static_Geometry(DX8VertexBufferClass *vb, DX8IndexBufferClass *ib, ResolvedGeometry &out);
	bool Submit_Road_Call(bool isBlend3, bool clampBase, const ResolvedGeometry &geometry, unsigned indexCount,
		TextureClass *baseTexture, TextureClass *noise1Texture, TextureClass *noise2Texture,
		const WorldHeightMap *map, const ShaderClass &shader);
	Render::TextureId Bind_Texture(TextureClass *texture);
	void Refuse(const char *reason, const std::string &detail = {});

	Render::Device &Layer;
	W3DLayerBuffers &Buffers;
	W3DLayerTextures &Textures;
	std::unique_ptr<W3DLayerTerrainDraw> Draw;
	std::unique_ptr<Scratch> ScratchData;
	std::map<std::string, unsigned> Refusals;
	CameraState ActiveCamera;
	int SceneWidth = 0;
	int SceneHeight = 0;
	unsigned Frame = 0;
	bool SceneActive = false;
	bool MapPrewarmed = false;
	bool TerrainEffectAttempted = false;
	bool VegetationEffectAttempted = false;
};
