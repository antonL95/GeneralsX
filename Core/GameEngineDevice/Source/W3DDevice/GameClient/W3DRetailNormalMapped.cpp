#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DLayerMeshDraw.h"

#include "WW3D2/RenderSkinGeometry.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/DrawableInfo.h"
#include "GameClient/Snow.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/RetailTerrainShadow.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/meshsortrule.h"
#include "WW3D2/dx8fvf.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8polygonrenderer.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/htree.h"
#include "WW3D2/lightenvironment.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/renderstats.h"
#include "WW3D2/shader.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/w3dbfmechunks.h"
#include "WW3D2/w3dfxmaterial.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <set>
#include <tuple>
#include <unordered_set>

namespace RetailFX
{

struct PackedMesh
{
	PackedMesh();
	~PackedMesh();
	PackedMesh(const PackedMesh &) = delete;
	PackedMesh &operator=(const PackedMesh &) = delete;

	struct Source
	{
		const W3dFx::Mesh *fx = nullptr;
		const Vector3 *position = nullptr;
		const Vector3 *normal = nullptr;
		const Vector2 *uv = nullptr;
		const unsigned *color = nullptr;
		const TriIndex *polygons = nullptr;
		Int vertexCount = 0;
		Int polygonCount = 0;
		unsigned pass = 0;
		unsigned material = 0;

		bool operator==(const Source &) const = default;
	} source;
	std::vector<NormalMappedVertex> vertices;
	std::vector<uint32_t> indices;
	struct Skin
	{
		std::vector<Matrix3D> bindTransforms;
		std::shared_ptr<const Render::SkinGeometry> geometry;
	};
	std::vector<Skin> skins;
	std::shared_ptr<const void> rigidStorage;
	std::uint64_t serial = 0;
	std::uint64_t generation = 0;
};

namespace
{
std::atomic<std::uint64_t> nextPackedMeshSerial{1};
std::atomic<RigidMeshObserver *> rigidObserver{nullptr};
std::atomic<LayerMeshObserver *> layerObserver{nullptr};

RigidMeshObserver *drawObserver()
{
	return DX8Wrapper::Observer_Thread() ? rigidObserver.load() : nullptr;
}
}

void Set_Rigid_Mesh_Observer(RigidMeshObserver *observer)
{
	rigidObserver.store(observer);
}

void Set_Layer_Mesh_Observer(LayerMeshObserver *observer)
{
	layerObserver.store(observer);
}

LayerMeshObserver *Layer_Mesh_Observer_For_Draw()
{
	auto *observer = layerObserver.load();
	return observer && DX8Wrapper::Observer_Thread() && observer->Effect_Scene_Active() ? observer : nullptr;
}

PackedMesh::PackedMesh() : serial(nextPackedMeshSerial.fetch_add(1)) {}

PackedMesh::~PackedMesh()
{
	if (!skins.empty() || rigidStorage)
		StaticGeometryLifetime::Note_Expired();
	if (auto *observer = rigidObserver.load())
		observer->Rigid_Released(serial);
}

namespace
{

constexpr auto normalMappedEffect = "shaders/compiled/normalmapped.fxo";

const HTreeClass *skinTree(const MeshClass &mesh, const MeshModelClass &model, std::size_t count)
{
	const auto *container = mesh.Get_Container();
	const auto *tree = container ? container->Get_HTree() : nullptr;
	const auto *links = const_cast<MeshModelClass &>(model).Get_Vertex_Bone_Links();
	if (!tree || !links || std::any_of(links, links + count, [tree](auto bone) { return bone >= tree->Num_Pivots(); }))
		return nullptr;
	return tree;
}

void composeSkin(MeshClass &mesh, const HTreeClass &tree, const PackedMesh &geometry,
	std::span<NormalMappedVertex> destination)
{
	auto &model = *mesh.Peek_Model();
	const auto *links = model.Get_Vertex_Bone_Links();
	std::copy(geometry.vertices.begin(), geometry.vertices.end(), destination.begin());
	const auto pose = mesh.Peek_Deformed_Pose();
	const auto *influences = geometry.source.fx ? model.Peek_Second_Skin_Influences() : nullptr;
	const auto *bindPose = influences ? &tree.Get_Bind_Pose() : nullptr;
	for (size_t i = 0; i < destination.size(); ++i)
	{
		const auto bone = links[i];
		const auto &transform = tree.Get_Transform(bone);
		auto &vertex = destination[i];
		const auto rotateBasis = [&](const float (&axis)[3], float (&result)[3]) {
			const Vector3 local(axis[0], axis[1], axis[2]);
			auto direction = transform.Rotate_Vector(local);
			if (influences && influences[i].Weight1 && influences[i].Bone1 < tree.Num_Pivots())
			{
				const auto &influence = influences[i];
				const auto second = influence.Bone1;
				const auto bindDirection = bindPose->Transforms[bone].Rotate_Vector(local);
				const auto secondLocal = bindPose->Inverses[second].Rotate_Vector(bindDirection);
				direction = direction * (influence.Weight0 / 100.0f) +
					tree.Get_Transform(second).Rotate_Vector(secondLocal) * (influence.Weight1 / 100.0f);
				direction.Normalize();
			}
			result[0] = direction.X;
			result[1] = direction.Y;
			result[2] = direction.Z;
		};
		const auto &position = pose.positions[i];
		const auto &normal = pose.normals[i];
		vertex.position[0] = position.X;
		vertex.position[1] = position.Y;
		vertex.position[2] = position.Z;
		vertex.normal[0] = normal.X;
		vertex.normal[1] = normal.Y;
		vertex.normal[2] = normal.Z;
		if (geometry.source.fx)
		{
			rotateBasis(geometry.vertices[i].tangent, vertex.tangent);
			rotateBasis(geometry.vertices[i].bitangent, vertex.bitangent);
		}
	}
}

class NormalMappedRuntime : public DX8_CleanupHook
{
public:
	NormalMappedRuntime() { DX8Wrapper::AddCleanupHook(this); }
	~NormalMappedRuntime() { DX8Wrapper::RemoveCleanupHook(this); }
	void ReleaseResources() override
	{
		for (auto &pass : passes)
			pass.reset();
		for (auto &pass : shadowed)
			pass.reset();
		composite.reset();
		initialized.fill(false);
		shadowsInitialized = false;
	}
	void ReAcquireResources() override {}

	std::array<std::unique_ptr<NativePass>, 2> passes;
	std::array<std::unique_ptr<NativePass>, 4> shadowed;
	std::unique_ptr<NativePass> composite;
	std::set<std::tuple<std::string, unsigned, unsigned, bool, bool>> traced;
	std::vector<NormalMappedVertex> posed;
	std::array<bool, 2> initialized{};
	std::array<bool, 2> reportedFailure{};
	bool shadowsInitialized = false;
};

std::unique_ptr<NormalMappedRuntime> runtime;

bool fillMesh(MeshModelClass &model, const W3dFx::Mesh *fx, PackedMesh &geometry,
	DX8PolygonRendererClass &renderer, unsigned material)
{
	const Int vertexCount = model.Get_Vertex_Count();
	const Int polygonCount = model.Get_Polygon_Count();
	if (vertexCount <= 0 || polygonCount <= 0 || (fx &&
		(fx->tangents.size() != static_cast<size_t>(vertexCount) || fx->bitangents.size() != static_cast<size_t>(vertexCount))))
		return false;
	const unsigned pass = renderer.Get_Pass();
	const auto *uv = model.Get_UV_Array(pass, 0);
	const auto *position = model.Get_Vertex_Array();
	const auto *normal = model.Get_Vertex_Normal_Array();
	const auto *color = model.Get_Color_Array(0, false);
	const auto *polys = model.MeshGeometryClass::Get_Polygon_Array();
	if (!uv || !position || !normal || !polys)
		return false;
	const PackedMesh::Source source{fx, position, normal, uv, color, polys, vertexCount, polygonCount, pass, material};
	if (source == geometry.source)
		return true;
	geometry.source = {};
	geometry.skins.clear();
	geometry.rigidStorage.reset();
	geometry.vertices.clear();
	geometry.vertices.reserve(vertexCount);
	for (Int i = 0; i < vertexCount; ++i)
	{
		const auto t = fx ? fx->tangents[i] : W3dFx::Float3{};
		const auto b = fx ? fx->bitangents[i] : W3dFx::Float3{};
		geometry.vertices.push_back({
			{position[i].X, position[i].Y, position[i].Z}, {normal[i].X, normal[i].Y, normal[i].Z},
			{t[0], t[1], t[2]}, {b[0], b[1], b[2]}, {uv[i].U, uv[i].V},
			{uv[i].U, uv[i].V}, color ? static_cast<uint32_t>(color[i]) : 0xffffffffu
		});
	}
	geometry.indices.clear();
	geometry.indices.reserve(renderer.Get_Index_Count());
	const auto *ids = fx ? &fx->passes[pass].ids : nullptr;
	for (Int i = 0; i < polygonCount; ++i)
	{
		if (ids && ids->size() > 1 && (*ids)[i] != material)
			continue;
		for (Int corner = 0; corner < 3; ++corner)
		{
			const auto index = static_cast<uint32_t>(polys[i][corner]);
			if (index >= static_cast<uint32_t>(vertexCount))
				return false;
			geometry.indices.push_back(index);
		}
	}
	if (geometry.indices.size() != renderer.Get_Index_Count())
		return false;
	geometry.source = source;
	++geometry.generation;
	return true;
}

std::optional<EffectInstanceSource> prepareEffectSkin(const MeshClass &mesh, MeshModelClass &model, PackedMesh &geometry)
{
	const auto *container = mesh.Get_Container();
	const auto *tree = container ? container->Get_HTree() : nullptr;
	if (!tree || tree->Num_Pivots() <= 0)
		return std::nullopt;
	const auto count = geometry.vertices.size();
	const auto *influences = model.Peek_Second_Skin_Influences();
	const auto *bind = influences && geometry.source.fx ? &tree->Get_Bind_Pose() : nullptr;
	const auto sameBind = [bind](const PackedMesh::Skin &cached) {
		if (!bind)
			return cached.bindTransforms.empty();
		return cached.bindTransforms.size() == bind->Transforms.size() &&
			std::memcmp(cached.bindTransforms.data(), bind->Transforms.data(),
				cached.bindTransforms.size() * sizeof(Matrix3D)) == 0;
	};
	for (const auto &cached : geometry.skins)
		if (sameBind(cached))
			return EffectInstanceSource{tree, cached.geometry, {}, nullptr};

	const auto array = [count]<typename T>(const T *data) {
		return data ? std::span(data, count) : std::span<const T>{};
	};
	Render::SkinSource input;
	input.positions = array(model.Get_Vertex_Array());
	input.normals = array(model.Get_Vertex_Normal_Array());
	input.positions1 = array(model.Peek_Second_Skin_Positions());
	input.normals1 = array(model.Peek_Second_Skin_Normals());
	input.influences = array(influences);
	input.boneLinks = array(model.Get_Vertex_Bone_Links());
	std::vector<Vector3> tangents, binormals;
	if (bind)
	{
		tangents.reserve(count);
		binormals.reserve(count);
		for (const auto &vertex : geometry.vertices)
		{
			tangents.emplace_back(vertex.tangent[0], vertex.tangent[1], vertex.tangent[2]);
			binormals.emplace_back(vertex.bitangent[0], vertex.bitangent[1], vertex.bitangent[2]);
		}
		input.tangents = tangents;
		input.binormals = binormals;
		input.bindTransforms = bind->Transforms;
		input.bindInverses = bind->Inverses;
	}
	auto skin = Render::Build_Skin_Geometry(input);
	if (!skin)
		return std::nullopt;
	auto owned = std::make_shared<const Render::SkinGeometry>(std::move(*skin));
	geometry.skins.push_back({bind ? bind->Transforms : std::vector<Matrix3D>{}, owned});
	return EffectInstanceSource{tree, std::move(owned), {}, nullptr};
}

std::optional<unsigned> selectMaterial(MeshModelClass &model, const W3dFx::Mesh &fx, unsigned pass,
	const VertexMaterialClass *vertexMaterial)
{
	if (pass >= fx.passes.size() || !vertexMaterial)
		return {};
	const auto &data = fx.passes[pass];
	if (data.ids.size() == 1 && !data.vertexMaterials.empty())
		return data.ids.front();
	if (data.ids.size() != static_cast<size_t>(model.Get_Polygon_Count()) || data.vertexMaterials.empty())
		return {};
	const auto crc = vertexMaterial->Get_CRC();
	for (unsigned polygon = 0; polygon < data.ids.size(); ++polygon)
	{
		const auto *polygonMaterial = model.Peek_Polygon_Material(polygon, pass);
		if (polygonMaterial && polygonMaterial->Get_CRC() == crc)
			return data.ids[polygon];
	}
	return {};
}

std::span<const NormalMappedVertex> poseMesh(MeshClass &mesh, const PackedMesh &geometry,
	std::span<NormalMappedVertex> destination)
{
	auto &model = *mesh.Peek_Model();
	if (!model.Get_Flag(MeshGeometryClass::SKIN))
		return geometry.vertices;

	const auto count = geometry.vertices.size();
	const auto *tree = skinTree(mesh, model, count);
	if (!tree)
		return {};

	if (destination.size() != count)
	{
		runtime->posed.resize(count);
		destination = runtime->posed;
	}
	RenderStats::instance().verticesInline.fetch_add(count, std::memory_order_relaxed);
	composeSkin(mesh, *tree, geometry, destination);
	return destination;
}

Register fromVector(const Vector3 &value)
{
	return {value.X, value.Y, value.Z, 0.0f};
}

bool isSkyboxMesh(MeshClass &mesh)
{
	RenderObjClass *root = &mesh;
	while (root->Get_Container())
		root = root->Get_Container();
	void *userData = root->Get_User_Data();
	if (!userData || *static_cast<const int *>(userData) == RenderObjClass::USER_DATA_MATERIAL_OVERRIDE)
		return false;
	const auto *info = static_cast<const DrawableInfo *>(userData);
	const Drawable *draw = info->m_drawable;
	if (!draw)
		return false;
	if (draw->isKindOf(KINDOF_SKYBOX))
		return true;
	const ThingTemplate *tmpl = draw->getTemplate();
	if (!tmpl)
		return false;
	for (const AsciiString &tag : tmpl->getRotWKObjectData().browser)
	{
		if (tag.compareNoCase("SKYBOXES") == 0)
			return true;
	}
	return false;
}

BlendFactor toBlendFactor(ShaderClass::SrcBlendFuncType src)
{
	switch (src)
	{
		case ShaderClass::SRCBLEND_ZERO: return BlendFactor::Zero;
		case ShaderClass::SRCBLEND_ONE: return BlendFactor::One;
		case ShaderClass::SRCBLEND_SRC_ALPHA: return BlendFactor::SrcAlpha;
		case ShaderClass::SRCBLEND_ONE_MINUS_SRC_ALPHA: return BlendFactor::InvSrcAlpha;
		default: return BlendFactor::One;
	}
}

BlendFactor toBlendFactor(ShaderClass::DstBlendFuncType dst)
{
	switch (dst)
	{
		case ShaderClass::DSTBLEND_ZERO: return BlendFactor::Zero;
		case ShaderClass::DSTBLEND_ONE: return BlendFactor::One;
		case ShaderClass::DSTBLEND_SRC_COLOR: return BlendFactor::SrcColor;
		case ShaderClass::DSTBLEND_ONE_MINUS_SRC_COLOR: return BlendFactor::InvSrcColor;
		case ShaderClass::DSTBLEND_SRC_ALPHA: return BlendFactor::SrcAlpha;
		case ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA: return BlendFactor::InvSrcAlpha;
		default: return BlendFactor::Zero;
	}
}

NativePass *ensureRetailPass(void *device, bool normalMapped, const char *label)
{
	if (!runtime)
		runtime = std::make_unique<NormalMappedRuntime>();
	const auto slot = normalMapped ? 0u : 1u;
	auto &pass = runtime->passes[slot];
	if (!runtime->initialized[slot])
	{
		runtime->initialized[slot] = true;
		if (const auto effect = loadEffectFile(normalMapped ? normalMappedEffect : "shaders/compiled/defaultw3d.fxo"))
			pass = normalMapped ? NativePass::makeNormalMapped(device, *effect, DX8Wrapper::Create_Effect_Shader9)
				: NativePass::makeDefaultMesh(device, *effect, DX8Wrapper::Create_Effect_Shader9);
		if (!pass)
			std::fprintf(stderr, "[RetailFX] Could not load %s\n", label);
	}
	return pass.get();
}

void ensureRetailShadowPasses(void *device)
{
	if (runtime->shadowsInitialized)
		return;
	runtime->shadowsInitialized = true;
	if (const auto effect = loadEffectFile(normalMappedEffect))
	{
		runtime->composite = NativePass::makeNormalMappedComposite(device, *effect, DX8Wrapper::Create_Effect_Shader9);
		if (runtime->composite)
			for (unsigned index = 0; index < runtime->shadowed.size(); ++index)
				runtime->shadowed[index] = NativePass::makeShadowedNormalMapped(device, *effect,
					DX8Wrapper::Create_Effect_Shader9, (index & 1u) != 0, (index & 2u) != 0);
	}
}

void writeSortedLight(float (&dst)[4], const Register &src)
{
	dst[0] = src[0];
	dst[1] = src[1];
	dst[2] = src[2];
	dst[3] = src[3];
}

Register readSortedLight(const float (&src)[4])
{
	return {src[0], src[1], src[2], src[3]};
}

bool drawEffectPass(
	void *device,
	bool normalMapped,
	const W3dFx::Material *material,
	unsigned meshPass,
	unsigned materialId,
	const char *meshName,
	TextureClass *diffuse,
	TextureClass *normalTexturePtr,
	VertexMaterialClass *vertexMaterial,
	const Matrix4x4 &world,
	std::span<const Register, 4> fog,
	std::span<const Register, 6> directional,
	std::span<const Register, 3> point,
	const Register &ambientLight,
	bool havePoint,
	float vertexOpacity,
	float overrideOpacity,
	bool alphaTest,
	uint8_t alphaRef,
	bool alphaBlend,
	bool depthWrite,
	bool twoSided,
	BlendFactor srcBlend,
	BlendFactor dstBlend,
	std::span<const NormalMappedVertex> vertices,
	std::span<const uint32_t> indices,
	const SortedRetailEffectRange *sorted,
	const char *writer,
	const Matrix4x4 *viewOverride = nullptr,
	RigidMeshObserver *heldObserver = nullptr,
	const RigidMeshDraw *heldDraw = nullptr,
	std::shared_ptr<const NativePass::PreparedSortedDraw> *preparedSorted = nullptr,
	const EffectInstanceSource *instances = nullptr)
{
	auto *layer = !sorted ? Layer_Mesh_Observer_For_Draw() : nullptr;
	const bool replace = layer && layer->Replaces_Retail_Mesh();
	const bool needsLegacyTransforms = !instances || !replace || layer->Wants_Legacy_Registers();
	if (!normalMapped && !replace)
		layer = nullptr;
	const char *label = normalMapped ? "NormalMapped Default_M" : "DefaultW3D Default";
	NativePass *pass = ensureRetailPass(device, normalMapped, label);
	if (!pass)
		return false;

	auto *shroud = TheTerrainRenderObject->getShroud();
	if (!shroud || shroud->getTextureWidth() <= 0 || shroud->getTextureHeight() <= 0 ||
		shroud->getCellWidth() <= 0.0f || shroud->getCellHeight() <= 0.0f)
		return false;

	auto *normal = nativeTexture(normalTexturePtr);
	auto *base = nativeTexture(diffuse);
	auto *mask = nativeTexture(shroud->getShroudTexture());
	D3DXMATRIX worldToShadow;
	float shadowTexel = 0.0f;
	void *shadow = nullptr;
	const bool useShadows = normalMapped && !alphaBlend && material && material->technique == 2 && TheRetailTerrainShadow &&
		TheRetailTerrainShadow->getAuthoredShadow(shadow, worldToShadow, shadowTexel);
	auto *cloudTexture = !normalMapped || useShadows ? TheTerrainRenderObject->peekCloudTexture() : nullptr;
	const auto cloud = nativeTexture(cloudTexture);
	if ((normalMapped && !normal) || !base || !mask)
		return false;

	const float scaleU = 1.0f / (shroud->getCellWidth() * static_cast<float>(shroud->getTextureWidth()));
	const float scaleV = 1.0f / (shroud->getCellHeight() * static_cast<float>(shroud->getTextureHeight()));
	const Register shroudUV{scaleU, scaleV,
		(shroud->getCellWidth() - shroud->getDrawOriginX()) * scaleU,
		(shroud->getCellHeight() - shroud->getDrawOriginY()) * scaleV};

	auto *device8 = DX8Wrapper::_Get_D3D_Device8();
	D3DXMATRIX view{}, projection{}, inverseView{};
	if (needsLegacyTransforms)
	{
		if (viewOverride)
			std::copy_n(&(*viewOverride)[0][0], 16, &view.m[0][0]);
		else if (FAILED(device8->GetTransform(D3DTS_VIEW, &view)))
			return false;
		if (FAILED(device8->GetTransform(D3DTS_PROJECTION, &projection)) ||
			!D3DXMatrixInverse(&inverseView, nullptr, &view))
			return false;
	}

	Register ambient{}, colorDiffuse{}, specular{}, emissive{};
	if (!normalMapped && vertexMaterial)
	{
		Vector3 color;
		vertexMaterial->Get_Ambient(&color);
		ambient = fromVector(color);
		vertexMaterial->Get_Diffuse(&color);
		colorDiffuse = fromVector(color);
		vertexMaterial->Get_Specular(&color);
		specular = fromVector(color);
		vertexMaterial->Get_Emissive(&color);
		emissive = fromVector(color);
	}
	const auto diffuseColor = material ? material->get<W3dFx::Float4>("DiffuseColor", {1.0f, 1.0f, 1.0f, 1.0f})
		: W3dFx::Float4{1.0f, 1.0f, 1.0f, 1.0f};

	if (useShadows)
		ensureRetailShadowPasses(device);

	MeshEffectParams params;
	for (unsigned i = 0; i < 4; ++i)
		params.world[i] = {world[i][0], world[i][1], world[i][2], world[i][3]};
	if (needsLegacyTransforms)
	{
		params.view = matrixRegisters(view);
		params.projection = matrixRegisters(projection);
		params.inverseView = matrixRegisters(inverseView);
	}
	params.useShadows = useShadows;
	if (useShadows)
		params.worldToShadow = matrixRegisters(worldToShadow);
	params.shadowTexel = shadowTexel;
	std::copy(fog.begin(), fog.end(), params.fog.begin());
	std::copy(directional.begin(), directional.end(), params.directional.begin());
	std::copy(point.begin(), point.end(), params.point.begin());
	params.shroud = shroudUV;
	params.ambientLight = ambientLight;
	params.diffuseColor = diffuseColor;
	params.colorAmbient = ambient;
	params.colorDiffuse = colorDiffuse;
	params.colorSpecular = specular;
	params.colorEmissive = emissive;
	params.cloud = W3DShaderManager::getRetailCloudUV();
	params.hasShininess = !normalMapped && vertexMaterial;
	params.shininess = params.hasShininess ? vertexMaterial->Get_Shininess() : 0.0f;
	params.opacity = normalMapped ? overrideOpacity : vertexOpacity;
	params.opacityOverride = overrideOpacity;
	params.material = material;
	const auto setBinding = [&](const Binding &binding, std::span<Register> floats, std::span<int>) {
		writeBinding(binding, params, floats);
	};
	struct NativeTextures
	{
		void *normal;
		void *base;
		void *mask;
		void *cloud;
		void *shadow;
	};
	const NativeTextures natives{normal, base, mask, cloud, shadow};
	const auto getTexture = [natives = &natives](std::string_view name) -> void * {
		if (name == "NormalMap") return natives->normal;
		if (name == "DiffuseTexture" || name == "Texture_0") return natives->base;
		if (name == "ShroudTexture") return natives->mask;
		if (name == "CloudTexture") return natives->cloud;
		if (name == "ShadowMap") return natives->shadow;
		return nullptr;
	};
	if (preparedSorted)
	{
		*preparedSorted = pass->prepareSorted(setBinding, getTexture, alphaTest, alphaBlend,
			depthWrite, twoSided, srcBlend, dstBlend, alphaRef);
		return *preparedSorted != nullptr;
	}

	struct LayerTextures
	{
		void *shadow;
		TextureClass *normal;
		TextureClass *diffuse;
		TextureClass *shroud;
		TextureClass *cloud;
	};
	const LayerTextures layerTextures{shadow, normalTexturePtr, diffuse, shroud->getShroudTexture(), cloudTexture};
	std::optional<LayerMeshSource> layerSource;
	if (layer)
	{
		layerSource = {heldDraw ? heldDraw->serial : 0, static_cast<unsigned>(meshPass), static_cast<unsigned>(materialId),
			[layerTextures = &layerTextures](std::string_view name) -> const void * {
				if (name == "ShadowMap")
					return layerTextures->shadow;
				const auto *texture = name == "NormalMap" ? layerTextures->normal :
					name == "DiffuseTexture" || name == "Texture_0" ? layerTextures->diffuse :
					name == "ShroudTexture" ? layerTextures->shroud :
					name == "CloudTexture" ? layerTextures->cloud : nullptr;
				return texture ? texture->Peek_D3D_Base_Texture() : nullptr;
			}, &params, instances};
	}
	const bool layerShadowReady = !layer || !useShadows || layer->Effect_Shadow_Ready(shadow);
	const auto draw = [&](NativePass &effectPass, bool shadowPass = false, bool layerOnly = false) {
		const auto *source = layerSource && (!replace || layerOnly) && (!shadowPass || layerShadowReady)
			? &*layerSource : nullptr;
		const bool drawn = effectPass.drawNormalMapped(device, vertices, indices, setBinding, getTexture,
			alphaTest, alphaBlend, depthWrite, twoSided, srcBlend, dstBlend, alphaRef, false, meshName ? meshName : "",
			sorted, source, layerOnly);
		if (drawn && !layerOnly && heldObserver != nullptr)
			heldObserver->Rigid_Drawn(*heldDraw);
		else if (drawn && !layerOnly && !sorted)
			DX8Wrapper::User_Pointer_Drawn(writer, {User_Pointer_Span(vertices)}, {User_Pointer_Span(indices)});
		return drawn;
	};
	const auto variant = (havePoint ? 1u : 0u) | (fog[0][0] != 0.0f ? 2u : 0u);
	const auto &shadowedPass = runtime->shadowed[variant];
	const bool shadowPair = useShadows && shadowedPass && runtime->composite;
	bool drewShadows = false;
	bool drawn = false;
	if (instances && !replace)
		return false;
	if (replace)
	{
		if (shadowPair && layerShadowReady)
		{
			layer->Begin_Effect_Batch();
			const bool prepared = draw(*shadowedPass, true, true) && draw(*runtime->composite, true, true);
			drewShadows = layer->End_Effect_Batch(prepared);
		}
		drawn = shadowPair ? drewShadows : draw(*pass, false, true);
		const unsigned passCount = shadowPair ? 2 : 1;
		layer->Retail_Mesh_Result(drawn ? passCount : 0, drawn ? 0 : passCount, instances && instances->sortedBounds);
	}
	if (!drawn)
	{
		if (instances)
			return false;
		drewShadows = shadowPair && draw(*shadowedPass, true) && draw(*runtime->composite, true);
		drawn = drewShadows || draw(*pass);
	}
	if (drewShadows && !replace && layerSource && !layerShadowReady)
		pass->drawNormalMapped(nullptr, vertices, indices, setBinding, getTexture,
			alphaTest, alphaBlend, depthWrite, twoSided, srcBlend, dstBlend, alphaRef, false, {}, nullptr,
			&*layerSource, true);
	if (drewShadows)
		label = "NormalMapped Default with authored shadows";
	static const bool traceEffects = std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS") != nullptr;
	if (drawn && traceEffects &&
		runtime->traced.emplace(meshName ? meshName : "", meshPass, materialId, alphaBlend, sorted != nullptr).second)
	{
		std::fprintf(stderr, "[RetailFX] Drew %s (%s)\n", label, meshName ? meshName : "");
		if (normalMapped)
			std::fprintf(stderr, "[RetailFX] NormalMapped batch (%s) pass=%u material=%u triangles=%zu blend=%d opacity=%.3f\n",
				meshName ? meshName : "", meshPass, materialId, indices.size() / 3, alphaBlend, overrideOpacity);
		else if (sorted)
			std::fprintf(stderr, "[RetailFX] DefaultW3D sorted (%s) triangles=%zu opacity=%.3f override=%.3f\n",
				meshName ? meshName : "", static_cast<std::size_t>(sorted->polygonCount), vertexOpacity, overrideOpacity);
	}
	const auto slot = normalMapped ? 0u : 1u;
	if (!drawn && !runtime->reportedFailure[slot])
	{
		std::fprintf(stderr, "[RetailFX] Could not bind or draw %s\n", label);
		runtime->reportedFailure[slot] = true;
	}
	return drawn;
}

bool drawSortedRetailMesh(void *device, const SortedRetailEffectRun &run,
	std::shared_ptr<const NativePass::PreparedSortedDraw> *prepared = nullptr)
{
	const auto &state = run.state;
	const auto &effect = run.effect;
	const auto &range = run.range;
	if (!TheTerrainRenderObject ||
		range.vertexCount == 0 || range.polygonCount == 0 || !state.material || !state.Textures[0])
		return false;

	std::array<Register, 4> fog;
	for (size_t i = 0; i < fog.size(); ++i)
		fog[i] = readSortedLight(effect.fog[i]);
	std::array<Register, 6> directional;
	for (size_t i = 0; i < directional.size(); ++i)
		directional[i] = readSortedLight(effect.directional[i]);
	std::array<Register, 3> point;
	for (size_t i = 0; i < point.size(); ++i)
		point[i] = readSortedLight(effect.point[i]);
	const Register ambientLight = readSortedLight(effect.ambientLight);

	const Matrix4x4 world = state.world.Transpose();
	return drawEffectPass(
		device,
		false,
		nullptr,
		0,
		0,
		effect.meshName,
		static_cast<TextureClass *>(state.Textures[0]),
		nullptr,
		state.material,
		world,
		fog,
		directional,
		point,
		ambientLight,
		effect.hasPointLight,
		effect.vertexOpacity,
		effect.overrideOpacity,
		effect.alphaTest,
		effect.alphaRef,
		effect.alphaBlend,
		effect.depthWrite,
		effect.twoSided,
		static_cast<BlendFactor>(effect.srcBlend),
		static_cast<BlendFactor>(effect.dstBlend),
		{},
		{},
		&range,
		"effect-mesh-sorted",
		&state.view,
		nullptr,
		nullptr,
		prepared);
}

std::size_t drawSortedRetailMeshes(std::span<const SortedRetailEffectRun> runs)
{
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device || runs.empty())
		return 0;
	const auto &first = runs.front();
	const auto *layer = Layer_Mesh_Observer_For_Draw();
	const bool replace = layer && layer->Replaces_Retail_Mesh();
	const auto observe = [&](const SortedRetailEffectRange &range) {
		return DX8Wrapper::Observe_Sorted_Effect(first.state, first.effect, range.startIndex, range.polygonCount,
			range.minVertex, range.vertexCount, first.insertSnapshot, replace);
	};
	if (runs.size() == 1)
	{
		if (replace && observe(first.range))
			return 1;
		if (!drawSortedRetailMesh(device, first))
			return 0;
		if (!replace)
			observe(first.range);
		return 1;
	}

	std::shared_ptr<const NativePass::PreparedSortedDraw> prepared;
	if (!drawSortedRetailMesh(device, first, &prepared))
		return 0;
	std::unordered_set<const SortedRetailEffectData *> matchingNodes;
	auto merged = first.range;
	std::size_t count = 1;
	for (const auto &run : runs.subspan(1))
	{
		const auto &next = run.range;
		if (next.baseVertex != merged.baseVertex || next.vertexStride != merged.vertexStride ||
			next.startIndex != merged.startIndex + merged.polygonCount * 3)
			break;
		if (&run.effect != &first.effect && !matchingNodes.contains(&run.effect))
		{
			std::shared_ptr<const NativePass::PreparedSortedDraw> other;
			if (!drawSortedRetailMesh(device, run, &other) || !NativePass::sameSortedState(*prepared, *other))
				break;
			matchingNodes.insert(&run.effect);
		}
		const unsigned vertexEnd = std::max(merged.minVertex + merged.vertexCount, next.minVertex + next.vertexCount);
		merged.minVertex = std::min(merged.minVertex, next.minVertex);
		merged.vertexCount = vertexEnd - merged.minVertex;
		merged.polygonCount += next.polygonCount;
		++count;
	}
	const auto submit = [&](const SortedRetailEffectRange &range) {
		if (replace && observe(range))
			return true;
		if (!NativePass::drawPreparedSorted(device, *prepared, range))
			return false;
		if (!replace)
			observe(range);
		return true;
	};
	if (submit(merged))
		return count;
	if (count > 1 && submit(first.range))
		return 1;
	return 0;
}

struct MemberLighting
{
	std::array<Register, 6> directional{};
	std::array<Register, 3> point{{{}, {}, {1.0f, 0.0f, 0.0f, 0.0f}}};
	Register ambient{};
	bool havePoint = false;
};

MemberLighting meshLighting(const LightEnvironmentClass &lights, const RGBColor &weatherScale)
{
	MemberLighting result;
	unsigned numDirectional = 0;
	for (Int i = 0; i < lights.Get_Light_Count(); ++i)
	{
		if (lights.isPointLight(i))
		{
			if (!result.havePoint)
			{
				result.point[0] = fromVector(lights.getPointDiffuse(i));
				result.point[1] = fromVector(lights.getPointCenter(i));
				result.point[2][0] = std::max(lights.getPointOrad(i), 1.0f);
				result.havePoint = true;
			}
		}
		else if (numDirectional < result.directional.size() / 2)
		{
			auto diffuseLight = fromVector(lights.Get_Light_Diffuse(i));
			diffuseLight[0] *= weatherScale.red;
			diffuseLight[1] *= weatherScale.green;
			diffuseLight[2] *= weatherScale.blue;
			result.directional[numDirectional * 2] = diffuseLight;
			result.directional[numDirectional * 2 + 1] = fromVector(lights.Get_Light_Direction(i));
			++numDirectional;
		}
	}
	result.ambient = fromVector(lights.Get_Equivalent_Ambient());
	result.ambient[0] *= weatherScale.red;
	result.ambient[1] *= weatherScale.green;
	result.ambient[2] *= weatherScale.blue;
	return result;
}

bool drawRetailMesh(MeshClass &mesh, TextureClass *diffuse, TextureClass *secondary,
	VertexMaterialClass *vertexMaterial, const ShaderClass &shader, const Matrix4x4 &world, DX8PolygonRendererClass &renderer,
	bool instancesOnly)
{
	if (!TheTerrainRenderObject || !diffuse ||
		ShaderClass::Is_Backface_Culling_Inverted() || isSkyboxMesh(mesh))
		return false;
	auto &model = *mesh.Peek_Model();
	const auto *fx = model.Peek_Fx_Materials();
	const bool normalMapped = fx && !fx->materials.empty();
	const auto *lights = mesh.Get_Lighting_Environment();
	auto *shroud = TheTerrainRenderObject->getShroud();
	if (!lights ||
		!shroud || shroud->getTextureWidth() <= 0 || shroud->getTextureHeight() <= 0 ||
		shroud->getCellWidth() <= 0.0f || shroud->getCellHeight() <= 0.0f)
		return false;
	const unsigned meshPass = renderer.Get_Pass();
	const auto materialId = normalMapped ? selectMaterial(model, *fx, meshPass, vertexMaterial) : std::optional(0u);
	if (!materialId || (normalMapped && (*materialId >= fx->materials.size() ||
		fx->materials[*materialId].effect != "normalmapped.fx")))
		return false;
	if (!normalMapped && (model.Get_Pass_Count() != 1 || meshPass != 0 ||
		secondary || !vertexMaterial || vertexMaterial->Peek_Mapper() ||
		shader.Get_Depth_Compare() != ShaderClass::PASS_LEQUAL))
		return false;
	if (normalMapped && mesh.Get_Animation_Opacity() == 1.0f &&
		model.Get_Flag(MeshGeometryClass::SORT) && WW3D::Is_Sorting_Enabled())
		return false;

	static const W3dFx::Material noFx{};
	const auto &material = normalMapped ? fx->materials[*materialId] : noFx;
	static const std::string noNormalName;
	const auto *normalNameFound = material.find<std::string>("NormalMap");
	const std::string &normalName = normalNameFound ? *normalNameFound : noNormalName;
	const auto diffuseColor = material.get<W3dFx::Float4>("DiffuseColor", {1.0f, 1.0f, 1.0f, 1.0f});
	if (normalMapped && (normalName.empty() || stricmp(normalName.c_str(), "None") == 0))
		return false;
	const float vertexOpacity = vertexMaterial ? vertexMaterial->Get_Opacity() : 1.0f;
	const float opacity = mesh.Get_Animation_Opacity() * mesh.Get_Alpha_Override();
	const bool shaderBlend = !normalMapped && (shader.Get_Src_Blend_Func() != ShaderClass::SRCBLEND_ONE ||
		shader.Get_Dst_Blend_Func() != ShaderClass::DSTBLEND_ZERO);
	const bool alphaBlend = normalMapped
		? (opacity < 1.0f || diffuseColor[3] < 1.0f || material.get<bool>("AlphaBlendEnable", false))
		: (shaderBlend || vertexOpacity < 1.0f || opacity < 1.0f);
	const bool useSorting = !normalMapped && WW3D::Is_Sorting_Enabled() &&
		model.Get_Sort_Level() == SORT_LEVEL_NONE &&
		retailMeshNeedsSorting({model.Get_Flag(MeshGeometryClass::SORT) != 0, mesh.Is_Additive() != 0, alphaBlend, shaderBlend,
			shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE, vertexOpacity < 1.0f || opacity < 1.0f});

	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return false;
	if (!ensureRetailPass(device, normalMapped, normalMapped ? "NormalMapped Default_M" : "DefaultW3D Default"))
		return false;

	TextureClass *normalTexture = normalMapped ? model.Peek_Fx_Normal_Map(*materialId) : nullptr;
	if (normalMapped && !nativeTexture(normalTexture))
		return false;

	PackedMesh temporary;
	auto &stored = renderer.Effect_Mesh();
	const bool cacheable = mesh.Class_ID() == RenderObjClass::CLASSID_MESH;
	if (cacheable && !stored)
		stored = std::make_shared<PackedMesh>();
	auto &geometry = cacheable ? *stored : temporary;
	if (!fillMesh(model, normalMapped ? fx : nullptr, geometry, renderer, *materialId))
		return false;
	auto *device8 = DX8Wrapper::_Get_D3D_Device8();
	const auto fog = fogBindings(device8);
	if (useSorting && !shaderBlend && opacity <= 0.0f)
		return true;
	auto *layer = Layer_Mesh_Observer_For_Draw();
	const bool skinned = model.Get_Flag(MeshGeometryClass::SKIN);
	std::optional<EffectInstanceSource> gpuInstances;
	if (cacheable && model.Get_Pass_Count() == 1 && !mesh.Has_Skin_Decal() &&
		layer && layer->Replaces_Retail_Mesh())
	{
		if (skinned)
			gpuInstances = prepareEffectSkin(mesh, model, geometry);
		else
		{
			if (!geometry.rigidStorage)
				geometry.rigidStorage = std::make_shared<const std::uint8_t>(0);
			gpuInstances = EffectInstanceSource{nullptr, {}, geometry.rigidStorage, nullptr};
		}
		if (gpuInstances && useSorting)
			gpuInstances->sortedBounds = &mesh.Get_Bounding_Sphere();
	}
	if (instancesOnly && !gpuInstances)
		return false;
	const bool shadowPass = normalMapped && !alphaBlend && material.technique == 2 && TheRetailTerrainShadow;
	const auto target = layer && !gpuInstances && !useSorting && !shadowPass && skinned
		? layer->Effect_Vertex_Target(geometry.vertices.size()) : std::span<NormalMappedVertex>{};
	auto vertices = gpuInstances ? std::span<const NormalMappedVertex>(geometry.vertices) : poseMesh(mesh, geometry, target);
	if (vertices.empty())
		return false;

	const auto [directional, point, ambientLight, havePoint] =
		meshLighting(*lights, SnowManager::drawSnapshot().cloudyLightScale);

	const bool alphaTest = normalMapped ? material.get<bool>("AlphaTestEnable", false) :
		shader.Get_Alpha_Test() != ShaderClass::ALPHATEST_DISABLE;
	const uint8_t alphaRef = static_cast<uint8_t>(std::clamp(static_cast<float>(0x60) * opacity, 0.0f, 255.0f));
	const BlendFactor srcBlend = shaderBlend ? toBlendFactor(shader.Get_Src_Blend_Func()) : BlendFactor::SrcAlpha;
	const BlendFactor dstBlend = shaderBlend ? toBlendFactor(shader.Get_Dst_Blend_Func()) : BlendFactor::InvSrcAlpha;
	const bool depthWrite = normalMapped
		? (shader.Get_Depth_Mask() == ShaderClass::DEPTH_WRITE_ENABLE && !alphaBlend)
		: ((!alphaBlend || shaderBlend) && shader.Get_Depth_Mask() == ShaderClass::DEPTH_WRITE_ENABLE);
	const bool twoSided = model.Get_Flag(MeshGeometryClass::TWO_SIDED) ||
		shader.Get_Cull_Mode() == ShaderClass::CULL_MODE_DISABLE;

	const char *writer = skinned ? "effect-mesh-skinned" : cacheable ? "effect-mesh-rigid" : "effect-mesh-rigid-temporary";
	auto *observer = skinned || gpuInstances ? nullptr : drawObserver();
	RigidMeshDraw rigid;
	bool held = false;
	const auto render = [&](const EffectInstanceSource *instances) {
		return drawEffectPass(
		device,
		normalMapped,
		&material,
		meshPass,
		*materialId,
		mesh.Get_Name(),
		diffuse,
		normalTexture,
		vertexMaterial,
		world,
		fog,
		directional,
		point,
		ambientLight,
		havePoint,
		vertexOpacity,
		opacity,
		alphaTest,
		alphaRef,
		alphaBlend,
		depthWrite,
		twoSided,
		srcBlend,
		dstBlend,
		vertices,
		geometry.indices,
		nullptr,
		writer,
		nullptr,
		held ? observer : nullptr,
		held ? &rigid : nullptr,
		nullptr,
		instances);
	};
	if (instancesOnly)
		return render(&*gpuInstances);
	if (useSorting)
	{
		if (gpuInstances && render(&*gpuInstances))
			return true;
		if (geometry.vertices.size() >= 65536u || geometry.indices.size() >= 65536u)
			return false;
		if (skinned && layer)
			layer->Skin_Fallback(meshPass, "sorted");
		if (gpuInstances && skinned)
			vertices = poseMesh(mesh, geometry, {});
		if (vertices.empty())
			return false;
		RenderStateStruct previous;
		DX8Wrapper::Get_Render_State(previous);
		SortingRendererClass::Ensure_Dynamic_Sorting_Capacity(
			static_cast<unsigned>(vertices.size()), static_cast<unsigned>(geometry.indices.size()));
		DynamicVBAccessClass vb(BUFFER_TYPE_DYNAMIC_SORTING, dynamic_fvf_type, static_cast<unsigned short>(vertices.size()));
		{
			DynamicVBAccessClass::WriteLockClass lock(&vb);
			VertexFormatXYZNDUV2 *dst = lock.Get_Formatted_Vertex_Array();
			for (size_t i = 0; i < vertices.size(); ++i)
			{
				const auto &src = vertices[i];
				dst[i].x = src.position[0];
				dst[i].y = src.position[1];
				dst[i].z = src.position[2];
				dst[i].nx = src.normal[0];
				dst[i].ny = src.normal[1];
				dst[i].nz = src.normal[2];
				dst[i].diffuse = src.color;
				dst[i].u1 = src.uv[0];
				dst[i].v1 = src.uv[1];
				dst[i].u2 = src.uv1[0];
				dst[i].v2 = src.uv1[1];
			}
		}
		DynamicIBAccessClass ib(BUFFER_TYPE_DYNAMIC_SORTING, static_cast<unsigned short>(geometry.indices.size()));
		{
			DynamicIBAccessClass::WriteLockClass lock(&ib);
			unsigned short *dst = lock.Get_Index_Array();
			for (size_t i = 0; i < geometry.indices.size(); ++i)
				dst[i] = static_cast<unsigned short>(geometry.indices[i]);
		}

		ShaderClass effectiveShader = shader;
		if (!shaderBlend && alphaBlend)
		{
			effectiveShader.Set_Src_Blend_Func(ShaderClass::SRCBLEND_SRC_ALPHA);
			effectiveShader.Set_Dst_Blend_Func(ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA);
			effectiveShader.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		}
		DX8Wrapper::Set_Shader(effectiveShader);
		DX8Wrapper::Set_Material(vertexMaterial);
		DX8Wrapper::Set_Texture(0, diffuse);
		DX8Wrapper::Set_Texture(1, secondary);
		DX8Wrapper::Set_Transform(D3DTS_WORLD, world);
		DX8Wrapper::Set_Vertex_Buffer(vb);
		DX8Wrapper::Set_Index_Buffer(ib, 0);

		SortedRetailEffectData effectData;
		effectData.twoSided = twoSided;
		effectData.alphaTest = alphaTest;
		effectData.alphaBlend = alphaBlend;
		effectData.depthWrite = depthWrite;
		effectData.alphaRef = alphaRef;
		effectData.srcBlend = static_cast<unsigned char>(srcBlend);
		effectData.dstBlend = static_cast<unsigned char>(dstBlend);
		effectData.vertexOpacity = vertexOpacity;
		effectData.overrideOpacity = opacity;
		effectData.hasPointLight = havePoint;
		for (size_t i = 0; i < fog.size(); ++i)
			writeSortedLight(effectData.fog[i], fog[i]);
		if (DX8Wrapper::Mesh_Draw_Tracked())
		{
			const auto &state = DX8Wrapper::Tracked_State();
			const auto trackedFog = fogBindings(state.Value(D3DRS_FOGENABLE).value_or(0),
				state.Value(D3DRS_FOGCOLOR).value_or(0), state.Value(D3DRS_FOGSTART).value_or(0),
				state.Value(D3DRS_FOGEND).value_or(std::bit_cast<std::uint32_t>(1.0f)));
			for (size_t i = 0; i < trackedFog.size(); ++i)
				writeSortedLight(effectData.trackedFog[i], trackedFog[i]);
		}
		for (size_t i = 0; i < directional.size(); ++i)
			writeSortedLight(effectData.directional[i], directional[i]);
		for (size_t i = 0; i < point.size(); ++i)
			writeSortedLight(effectData.point[i], point[i]);
		writeSortedLight(effectData.ambientLight, ambientLight);
		std::snprintf(effectData.meshName, sizeof(effectData.meshName), "%s", mesh.Get_Name());

		SortingRendererClass::Insert_Triangles_With_Effect(
			mesh.Get_Bounding_Sphere(),
			0,
			static_cast<unsigned short>(geometry.indices.size() / 3),
			0,
			static_cast<unsigned short>(vertices.size()),
			effectData);

		DX8Wrapper::Set_Render_State(previous);
		return true;
	}

	if (observer && cacheable)
	{
		rigid = {geometry.serial, geometry.generation, mesh.Get_Name(), vertices, geometry.indices};
		held = observer->Rigid_Prepare(rigid);
	}
	bool drawn = render(gpuInstances ? &*gpuInstances : nullptr);
	if (skinned && layer && (!gpuInstances || !drawn))
		layer->Skin_Fallback(meshPass, mesh.Has_Skin_Decal() ? "skin-decal-pass" : "skin-effect-pass");
	if (!drawn && gpuInstances)
	{
		vertices = poseMesh(mesh, geometry, {});
		drawn = !vertices.empty() && render(nullptr);
	}
	if (drawn && observer && !cacheable)
		observer->Rigid_Temporary_Drawn((vertices.size() * sizeof(vertices[0])) + (geometry.indices.size() * sizeof(geometry.indices[0])));
	if (drawn && skinned)
		MeshClass::Note_Skin_Draw(MESH_SKIN_ROUTE_EFFECT, &mesh, vertices.size() * sizeof(vertices[0]));
	return drawn;
}

}

void prepareRetailMeshPasses()
{
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return;
	ensureRetailPass(device, true, "NormalMapped Default_M");
	ensureRetailPass(device, false, "DefaultW3D Default");
	ensureRetailShadowPasses(device);
}

void prewarmRetailMesh(MeshClass &mesh, W3DLayerMeshDraw *meshDraw, bool registerModel)
{
	if (mesh.Class_ID() != RenderObjClass::CLASSID_MESH || mesh.Has_Skin_Decal())
		return;
	auto *model = mesh.Peek_Model();
	if (!model || model->Get_Pass_Count() != 1 || model->Get_Vertex_Count() <= 0 || model->Get_Polygon_Count() <= 0)
		return;
	if (!model->Has_Polygon_Renderers())
	{
		if (!registerModel)
			return;
		model->Register_For_Rendering();
	}
	const auto *fx = model->Peek_Fx_Materials();
	const bool normalMapped = fx && !fx->materials.empty();
	const bool skinned = model->Get_Flag(MeshGeometryClass::SKIN) != 0;
	auto &renderers = model->Peek_Polygon_Renderers();
	for (DX8PolygonRendererListIterator it(&renderers); !it.Is_Done(); it.Next())
	{
		auto *renderer = it.Peek_Obj();
		if (!renderer)
			continue;
		const unsigned meshPass = renderer->Get_Pass();
		if (meshPass != 0)
			continue;
		const VertexMaterialClass *vertexMaterial = model->Has_Material_Array(meshPass)
			? model->Peek_Material(0, meshPass) : model->Peek_Single_Material(meshPass);
		const auto materialId = normalMapped ? selectMaterial(*model, *fx, meshPass, vertexMaterial) : std::optional(0u);
		if (!materialId || (normalMapped && (*materialId >= fx->materials.size() ||
			fx->materials[*materialId].effect != "normalmapped.fx")))
			continue;
		auto &stored = renderer->Effect_Mesh();
		if (!stored)
			stored = std::make_shared<PackedMesh>();
		if (!fillMesh(*model, normalMapped ? fx : nullptr, *stored, *renderer, *materialId))
			continue;
		if (!meshDraw)
			continue;
		if (skinned)
		{
			if (const auto skin = prepareEffectSkin(mesh, *model, *stored); skin && skin->geometry)
				meshDraw->Prewarm_Effect_Mesh(skin->geometry, {}, std::as_bytes(std::span(stored->vertices)), stored->indices);
		}
		else
		{
			if (!stored->rigidStorage)
				stored->rigidStorage = std::make_shared<const std::uint8_t>(0);
			meshDraw->Prewarm_Effect_Mesh({}, stored->rigidStorage, std::as_bytes(std::span(stored->vertices)), stored->indices);
		}
	}
}

void installRetailMeshDraw()
{
	DX8TextureCategoryClass::Set_Effect_Draw(drawRetailMesh);
	SortingRendererClass::Set_Effect_Draw(drawSortedRetailMeshes);
}

void removeRetailMeshDraw()
{
	DX8TextureCategoryClass::Set_Effect_Draw(nullptr);
	SortingRendererClass::Set_Effect_Draw(nullptr);
	runtime.reset();
}

}
