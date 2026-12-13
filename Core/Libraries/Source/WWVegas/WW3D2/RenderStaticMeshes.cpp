#include "RenderStaticMeshes.h"

#include "RenderSkinGeometry.h"
#include "WW3D2/meshmdl.h"
#include "w3dbfmechunks.h"

namespace Render
{
namespace
{

template<typename T>
std::span<const T> Values(const T *data, std::size_t count)
{
	return data ? std::span(data, count) : std::span<const T>{};
}

BufferId Upload(Device &device, BufferUsage usage, std::span<const std::byte> data)
{
	if (data.empty() || data.size() > UINT32_MAX)
		return {};
	BufferDesc desc;
	desc.usage = usage;
	desc.bytes = static_cast<std::uint32_t>(data.size());
	desc.initialData = data.data();
	return device.Create_Buffer(desc);
}

}

StaticMeshes::~StaticMeshes()
{
	for (const auto &model : Models)
		for (const auto &stream : model.second)
			Release(stream.second);
	for (const auto &geometry : Detailed)
		Release(geometry.second);
}

void StaticMeshes::Begin_Frame()
{
	const std::uint64_t expiredGen = StaticGeometryLifetime::Expired_Generation();
	if (SweepGeneration == expiredGen)
		return;
	SweepGeneration = expiredGen;
	for (auto it = Models.begin(); it != Models.end();)
	{
		if (!it->first.expired())
		{
			++it;
			continue;
		}
		for (const auto &stream : it->second)
			Release(stream.second);
		it = Models.erase(it);
	}
	for (auto it = Detailed.begin(); it != Detailed.end();)
	{
		if (!it->first.expired())
		{
			++it;
			continue;
		}
		Release(it->second);
		it = Detailed.erase(it);
	}
}

const StaticMesh *StaticMeshes::Find_Detailed(const std::shared_ptr<const SkinGeometry> &skin,
	std::span<const std::byte> vertices, std::span<const std::uint32_t> indices)
{
	return skin && !skin->vertices.empty() ? Find_Detailed(skin, skin.get(), vertices, indices) : nullptr;
}

const StaticMesh *StaticMeshes::Find_Rigid(const std::shared_ptr<const void> &lifetime,
	std::span<const std::byte> vertices, std::span<const std::uint32_t> indices)
{
	return lifetime ? Find_Detailed(lifetime, nullptr, vertices, indices) : nullptr;
}

const StaticMesh *StaticMeshes::Find_Detailed(const std::shared_ptr<const void> &lifetime, const SkinGeometry *skin,
	std::span<const std::byte> vertices, std::span<const std::uint32_t> indices)
{
	if (indices.empty() || indices.size_bytes() > UINT32_MAX)
		return nullptr;
	if (const auto found = Detailed.find(lifetime); found != Detailed.end())
		return &found->second;
	StaticMesh mesh;
	mesh.indexCount = static_cast<std::uint32_t>(indices.size());
	mesh.format = IndexFormat::UInt32;
	mesh.geometry = skin;
	mesh.vertices = Upload(Layer, BufferUsage::Vertex, vertices);
	if (skin)
	{
		mesh.highestBone = skin->highestBone;
		mesh.skin = Upload(Layer, BufferUsage::Vertex, std::as_bytes(std::span(skin->vertices)));
	}
	mesh.indices = Upload(Layer, BufferUsage::Index, std::as_bytes(indices));
	if (!mesh.vertices || (skin && !mesh.skin) || !mesh.indices)
	{
		Release(mesh);
		return nullptr;
	}
	return &Detailed.emplace(lifetime, mesh).first->second;
}

const StaticMesh *StaticMeshes::Find(const MeshModelClass &model)
{
	if (model.Get_Vertex_Count() <= 0 || model.Get_Polygon_Count() <= 0)
		return nullptr;
	auto &source = const_cast<MeshModelClass &>(model);
	const auto *uv = source.Get_UV_Array();
	auto &streams = Models[source.Static_Geometry_Lifetime()];
	if (const auto found = streams.find(uv); found != streams.end())
		return &found->second;

	const auto count = static_cast<std::size_t>(source.Get_Vertex_Count());
	const auto *positions = source.Get_Vertex_Array();
	std::vector<StaticMeshVertex> vertices(count);
	for (std::size_t i = 0; i < count; ++i)
		vertices[i] = {{positions[i].X, positions[i].Y, positions[i].Z},
			{uv ? uv[i].X : 0.0f, uv ? uv[i].Y : 0.0f}};

	std::optional<SkinGeometry> geometry;
	if (source.Get_Flag(MeshGeometryClass::SKIN))
	{
		SkinSource skin;
		skin.positions = Values(positions, count);
		skin.positions1 = Values(source.Peek_Second_Skin_Positions(), count);
		skin.normals1 = Values(source.Peek_Second_Skin_Normals(), count);
		skin.influences = Values(source.Peek_Second_Skin_Influences(), count);
		skin.boneLinks = Values(source.Get_Vertex_Bone_Links(), count);
		geometry = Build_Skin_Geometry(skin);
		if (!geometry)
			return nullptr;
	}

	const auto polygons = Values(source.Get_Polygon_Array(), source.Get_Polygon_Count());
	if (polygons.empty() || polygons.size_bytes() > UINT32_MAX)
		return nullptr;
	static_assert(sizeof(TriIndex) == 3 * sizeof(std::uint16_t) || sizeof(TriIndex) == 3 * sizeof(std::uint32_t));
	StaticMesh mesh;
	mesh.format = sizeof(TriIndex) == 3 * sizeof(std::uint16_t) ? IndexFormat::UInt16 : IndexFormat::UInt32;
	mesh.indexCount = static_cast<std::uint32_t>(polygons.size() * 3);
	mesh.vertices = Upload(Layer, BufferUsage::Vertex, std::as_bytes(std::span<const StaticMeshVertex>(vertices)));
	mesh.indices = Upload(Layer, BufferUsage::Index, std::as_bytes(polygons));
	if (geometry)
	{
		mesh.highestBone = geometry->highestBone;
		mesh.skin = Upload(Layer, BufferUsage::Vertex, std::as_bytes(std::span<const SkinVertex>(geometry->vertices)));
	}
	if (!mesh.vertices || !mesh.indices || (geometry && !mesh.skin))
	{
		Release(mesh);
		return nullptr;
	}
	return &streams.emplace(uv, mesh).first->second;
}

void StaticMeshes::Release(const StaticMesh &mesh)
{
	Layer.Release_Buffer(mesh.vertices);
	Layer.Release_Buffer(mesh.skin);
	Layer.Release_Buffer(mesh.indices);
}

}
