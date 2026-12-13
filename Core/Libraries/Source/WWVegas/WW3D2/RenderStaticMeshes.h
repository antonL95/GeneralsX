#pragma once

#include "RenderDevice.h"

#include <map>
#include <memory>
#include <span>

class MeshModelClass;
class Vector2;
struct StaticGeometryLifetime;

namespace Render
{

struct SkinGeometry;

struct StaticMeshVertex
{
	float position[3];
	float uv[2];
};

struct StaticMesh
{
	BufferId vertices, skin, indices;
	IndexFormat format = IndexFormat::UInt16;
	std::uint32_t indexCount = 0;
	std::uint32_t highestBone = 0;
	const SkinGeometry *geometry = nullptr;
};

class StaticMeshes
{
public:
	explicit StaticMeshes(Device &device) : Layer(device) {}
	~StaticMeshes();
	StaticMeshes(const StaticMeshes &) = delete;
	StaticMeshes &operator=(const StaticMeshes &) = delete;
	void Begin_Frame();
	const StaticMesh *Find(const MeshModelClass &model);
	const StaticMesh *Find_Detailed(const std::shared_ptr<const SkinGeometry> &skin,
		std::span<const std::byte> vertices, std::span<const std::uint32_t> indices);
	const StaticMesh *Find_Rigid(const std::shared_ptr<const void> &lifetime,
		std::span<const std::byte> vertices, std::span<const std::uint32_t> indices);

private:
	using Streams = std::map<const Vector2 *, StaticMesh>;

	void Release(const StaticMesh &mesh);
	const StaticMesh *Find_Detailed(const std::shared_ptr<const void> &lifetime, const SkinGeometry *skin,
		std::span<const std::byte> vertices, std::span<const std::uint32_t> indices);
	Device &Layer;
	std::map<std::weak_ptr<const StaticGeometryLifetime>, Streams, std::owner_less<>> Models;
	std::map<std::weak_ptr<const void>, StaticMesh, std::owner_less<>> Detailed;
	std::uint64_t SweepGeneration = 0;
};

}
