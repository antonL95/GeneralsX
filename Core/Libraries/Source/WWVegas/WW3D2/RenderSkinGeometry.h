#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

class Matrix3D;
class Vector3;
namespace W3dBfme { struct Influence; }

namespace Render
{

struct SkinVertex
{
	float position1[3]{};
	float normal1[3]{};
	float tangent1[3]{};
	float binormal1[3]{};
	float bones[2]{};
	float weights[2]{1.0f, 0.0f};
};

struct SkinSource
{
	std::span<const Vector3> positions, positions1, normals, normals1, tangents, binormals;
	std::span<const W3dBfme::Influence> influences;
	std::span<const Matrix3D> bindTransforms, bindInverses;
	std::span<const std::uint16_t> boneLinks;
};

struct SkinGeometry
{
	struct BoneBound
	{
		std::uint32_t bone;
		std::array<float, 3> minimum, maximum;
	};
	std::vector<SkinVertex> vertices;
	std::vector<BoneBound> bounds;
	std::uint32_t highestBone = 0;
	bool blended = false;
};

std::optional<SkinGeometry> Build_Skin_Geometry(const SkinSource &source);

}
