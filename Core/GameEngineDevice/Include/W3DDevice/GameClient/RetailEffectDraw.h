#pragma once

#include "WW3D2/retailfx.h"
#include "WW3D2/retailfxprogram.h"

#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

struct SortedRetailEffectRange;
namespace RetailShader { struct PassRecord; }

class MeshClass;
class HTreeClass;
class SphereClass;
namespace Render { struct SkinGeometry; }

namespace RetailFX
{

void installRetailMeshDraw();
void removeRetailMeshDraw();

struct WaterVertex
{
	float x;
	float y;
	float z;
	float terrain[3];
	float uv[2]{};
	float wave[2]{};
};

struct RiverWaterVertex
{
	float position[3];
	uint32_t color;
	float uv[2];
	float edge[2];
};

struct TerrainVertex
{
	float position[3];
	float normal[3];
	uint32_t diffuse;
	float uv[2];
	uint32_t fill;
};

struct VegetationVertex
{
	float position[3];
	float normal[3];
	float uv[2];
	float sway[2];
	uint32_t color;
};

enum class BlendFactor : uint8_t
{
	Zero,
	One,
	SrcColor,
	InvSrcColor,
	SrcAlpha,
	InvSrcAlpha,
	DestColor,
};

struct NormalMappedVertex
{
	float position[3];
	float normal[3];
	float tangent[3];
	float bitangent[3];
	float uv[2];
	float uv1[2]{};
	uint32_t color = 0xffffffffu;
};

struct RigidMeshDraw
{
	std::uint64_t serial = 0;
	std::uint64_t generation = 0;
	const char *mesh = "";
	std::span<const NormalMappedVertex> vertices;
	std::span<const uint32_t> indices;
};

struct LayerMeshSource
{
	std::uint64_t heldSerial = 0;
	unsigned meshPass = 0;
	unsigned material = 0;
	std::function<const void *(std::string_view)> texture;
	const MeshEffectParams *params = nullptr;
	const struct EffectInstanceSource *instances = nullptr;
};

struct EffectInstanceSource
{
	const HTreeClass *tree = nullptr;
	std::shared_ptr<const Render::SkinGeometry> geometry;
	std::shared_ptr<const void> rigid;
	const SphereClass *sortedBounds = nullptr;
};

struct LayerMeshSampler
{
	unsigned slot = 0;
	const void *texture = nullptr;
	std::span<const std::pair<std::uint32_t, std::uint32_t>> states;
	bool white = false;
};

struct LayerMeshDraw
{
	const LayerMeshSource &source;
	std::span<const NormalMappedVertex> vertices;
	std::span<const std::uint32_t> indices;
	const Program &vertex;
	const Program &pixel;
	const Registers &legacyVertexRegisters;
	const Registers &legacyPixelRegisters;
	std::span<const std::pair<std::uint32_t, std::uint32_t>> states;
	std::span<const LayerMeshSampler> samplers;
	const char *label = nullptr;
	bool defaultMesh = false;
};

struct LayerGpuParticleDraw
{
	std::span<const std::byte> vertices;
	std::span<const std::uint16_t> indices;
	const Program &vertex;
	const Program &pixel;
	const Registers &vertexRegisters;
	const Registers &pixelRegisters;
	std::span<const std::pair<std::uint32_t, std::uint32_t>> states;
	std::span<const LayerMeshSampler> samplers;
	const char *label = nullptr;
};

class LayerMeshObserver
{
public:
	virtual bool Effect_Scene_Active() const = 0;
	virtual bool Replaces_Retail_Mesh() const = 0;
	virtual void Retail_Mesh_Result(unsigned submitted, unsigned fallback, bool sorted = false) = 0;
	virtual void Begin_Effect_Batch() = 0;
	virtual bool End_Effect_Batch(bool prepared) = 0;
	virtual bool Effect_Shadow_Ready(const void *texture) = 0;
	virtual bool Effect_Mesh_Draw(const LayerMeshDraw &draw) = 0;
	virtual void Skin_Fallback(unsigned pass, const char *reason) = 0;
	virtual std::span<NormalMappedVertex> Effect_Vertex_Target(std::size_t) { return {}; }
	virtual bool Wants_Legacy_Registers() const { return false; }
	virtual bool Effect_Gpu_Particle_Draw(const LayerGpuParticleDraw &) { return false; }

protected:
	~LayerMeshObserver() = default;
};

void Set_Layer_Mesh_Observer(LayerMeshObserver *observer);
LayerMeshObserver *Layer_Mesh_Observer_For_Draw();

class RigidMeshObserver
{
public:
	virtual bool Rigid_Prepare(const RigidMeshDraw &draw) = 0;
	virtual void Rigid_Drawn(const RigidMeshDraw &draw) = 0;
	virtual void Rigid_Temporary_Drawn(std::uint64_t bytes) = 0;
	virtual void Rigid_Released(std::uint64_t serial) = 0;

protected:
	~RigidMeshObserver() = default;
};

void Set_Rigid_Mesh_Observer(RigidMeshObserver *observer);

class HeldArrayObserver
{
public:
	virtual bool Held_Prepare(std::uint64_t serial, std::uint64_t generation, const char *name, const void *vertices,
		std::uint32_t vertexBytes, const void *indices, std::uint32_t indexBytes) = 0;
	virtual void Held_Drawn(std::uint64_t serial, const char *name, std::uint64_t bytes) = 0;
	virtual void Held_Released(std::uint64_t serial) = 0;

protected:
	~HeldArrayObserver() = default;
};

void Set_Held_Array_Observer(HeldArrayObserver *observer);
HeldArrayObserver *Held_Array_Observer_For_Draw();
void Release_Held_Array(std::uint64_t serial);
std::uint64_t Next_Held_Serial();

class NativePass
{
public:
	struct WaterLayerProgram
	{
		const Program &vertex;
		const Program &pixel;
		const RetailShader::PassRecord &state;
	};

	~NativePass();
	struct PreparedSortedDraw;

	using CreateShader = void *(*)(bool, const uint32_t *);
	static std::unique_ptr<NativePass> makeWater(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeFullWater(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makePcaWater(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeRiverWater(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeTerrain(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeTerrainWithShadows(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeNormalMapped(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeShadowedNormalMapped(void *device, const Effect &effect,
		CreateShader createShader, bool pointLight, bool fog);
	static std::unique_ptr<NativePass> makeNormalMappedComposite(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeDefaultMesh(void *device, const Effect &effect, CreateShader createShader);
	static std::unique_ptr<NativePass> makeVegetation(void *device, const Effect &effect, CreateShader createShader);
	std::optional<WaterLayerProgram> pcaLayerProgram() const;

	bool drawWater(void *device, std::span<const WaterVertex> vertices, std::span<const uint16_t> indices,
		const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture, bool additive);
	bool drawRiverWater(void *device, std::span<const RiverWaterVertex> vertices, std::span<const uint16_t> indices,
		const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture);
	bool drawTerrain(void *device, std::span<const TerrainVertex> base, std::span<const uint32_t> baseIndices,
		std::span<const TerrainVertex> blend, std::span<const uint32_t> blendIndices,
		const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture,
		std::span<const TerrainVertex> third = {}, std::span<const uint32_t> thirdIndices = {}, void *thirdAtlas = nullptr);
	bool drawNormalMapped(void *device, std::span<const NormalMappedVertex> vertices, std::span<const uint32_t> indices,
		const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture,
		bool alphaTest, bool alphaBlend, bool depthWrite, bool twoSided,
		BlendFactor srcBlend = BlendFactor::SrcAlpha, BlendFactor dstBlend = BlendFactor::InvSrcAlpha,
		uint8_t alphaRef = 0x60, bool alphaTestLessEqual = false, std::string_view label = {},
		const SortedRetailEffectRange *sorted = nullptr, const LayerMeshSource *layerSource = nullptr, bool layerOnly = false);
	std::shared_ptr<const PreparedSortedDraw> prepareSorted(const SetBinding &setBinding,
		const std::function<void *(std::string_view)> &getTexture,
		bool alphaTest, bool alphaBlend, bool depthWrite, bool twoSided,
		BlendFactor srcBlend, BlendFactor dstBlend, uint8_t alphaRef) const;
	static bool sameSortedState(const PreparedSortedDraw &left, const PreparedSortedDraw &right);
	static bool drawPreparedSorted(void *device, const PreparedSortedDraw &prepared, const SortedRetailEffectRange &range);
	bool drawVegetation(void *device, std::span<const VegetationVertex> vertices, std::span<const uint16_t> indices,
		const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture);

private:
	enum class Kind
	{
		Water, FullWater, PcaWater, RiverWater, Terrain, ShadowTerrain, NormalMapped, ShadowedNormalMapped,
		NormalMappedComposite, DefaultMesh, Vegetation
	};
	struct Data;
	explicit NativePass(std::unique_ptr<Data> data);
	static std::unique_ptr<NativePass> make(void *device, const Effect &effect, CreateShader createShader,
		Kind kind, unsigned pixelVariant = 0);
	std::unique_ptr<Data> m_data;
};

}
