#pragma once

#include "RenderDevice.h"

#include <map>
#include <memory>

class MeshModelClass;
class Vector2;
struct StaticGeometryLifetime;

namespace Render
{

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

private:
	using Streams = std::map<const Vector2 *, StaticMesh>;

	void Release(const StaticMesh &mesh);
	Device &Layer;
	std::map<std::weak_ptr<const StaticGeometryLifetime>, Streams, std::owner_less<>> Models;
};

}
