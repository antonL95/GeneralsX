#include "RenderSkinGeometry.h"

#include "WWMath/matrix3d.h"
#include "w3dbfmechunks.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace Render
{
namespace
{

void Store(float (&out)[3], const Vector3 &value)
{
	out[0] = value.X;
	out[1] = value.Y;
	out[2] = value.Z;
}

void Store_Second_Direction(float (&out)[3], const Vector3 &value, const Matrix3D &first, const Matrix3D &secondInverse)
{
	Vector3 bindDirection, secondDirection;
	Matrix3D::Rotate_Vector(first, value, &bindDirection);
	Matrix3D::Rotate_Vector(secondInverse, bindDirection, &secondDirection);
	Store(out, secondDirection);
}

}

std::optional<SkinGeometry> Build_Skin_Geometry(const SkinSource &source)
{
	const auto count = source.positions.size();
	for (const auto values : {source.positions1, source.normals, source.normals1, source.tangents, source.binormals})
		if (!values.empty() && values.size() != count)
			return std::nullopt;
	if (count == 0 || (!source.influences.empty() && source.influences.size() != count) ||
		(!source.boneLinks.empty() && source.boneLinks.size() != count) ||
		(source.influences.empty() && source.boneLinks.empty()))
		return std::nullopt;

	SkinGeometry result;
	result.vertices.resize(count);
	std::map<std::uint32_t, SkinGeometry::BoneBound> bounds;
	bool conservative = true;
	const auto addBound = [&](std::uint32_t bone, const Vector3 &point) {
		const std::array axes{point.X, point.Y, point.Z};
		if (!std::ranges::all_of(axes, [](float value) { return std::isfinite(value); }))
		{
			conservative = false;
			return;
		}
		auto &box = bounds.try_emplace(bone, SkinGeometry::BoneBound{bone, axes, axes}).first->second;
		for (std::size_t axis = 0; axis < axes.size(); ++axis)
		{
			box.minimum[axis] = std::min(box.minimum[axis], axes[axis]);
			box.maximum[axis] = std::max(box.maximum[axis], axes[axis]);
		}
	};
	for (std::size_t i = 0; i < count; ++i)
	{
		const auto influence = source.influences.empty() ? W3dBfme::Influence{} : source.influences[i];
		const auto first = source.boneLinks.empty() ? influence.Bone0 : source.boneLinks[i];
		auto &vertex = result.vertices[i];
		vertex.bones[0] = static_cast<float>(first);
		addBound(first, source.positions[i]);
		result.highestBone = std::max(result.highestBone, std::uint32_t(first));
		if (influence.Weight1 == 0 || source.positions1.empty())
			continue;
		const auto second = influence.Bone1;
		addBound(second, source.positions1[i]);
		conservative = conservative && influence.Weight0 + influence.Weight1 == 100;
		vertex.bones[1] = static_cast<float>(second);
		vertex.weights[0] = influence.Weight0 / 100.0f;
		vertex.weights[1] = influence.Weight1 / 100.0f;
		result.highestBone = std::max(result.highestBone, std::uint32_t(second));
		result.blended = true;
		Store(vertex.position1, source.positions1[i]);
		if (!source.normals1.empty())
			Store(vertex.normal1, source.normals1[i]);
		if (source.tangents.empty() && source.binormals.empty())
			continue;
		if (first >= source.bindTransforms.size() || second >= source.bindInverses.size())
			return std::nullopt;
		if (!source.tangents.empty())
			Store_Second_Direction(vertex.tangent1, source.tangents[i], source.bindTransforms[first], source.bindInverses[second]);
		if (!source.binormals.empty())
			Store_Second_Direction(vertex.binormal1, source.binormals[i], source.bindTransforms[first], source.bindInverses[second]);
	}
	if (conservative)
		for (const auto &bound : bounds)
			result.bounds.push_back(bound.second);
	return result;
}

}
