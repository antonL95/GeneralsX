/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

#include "WWLib/always.h"
#include <cstdint>
#include <span>

class SortingNodeStruct;
class SphereClass;
namespace Render { struct InstanceDraw; struct ScissorRect; struct SortNode; }
struct RenderStateStruct;
struct VertexFormatXYZNDUV2;

struct SortedRetailEffectData
{
	bool twoSided = false;
	bool alphaTest = false;
	bool alphaBlend = true;
	bool depthWrite = false;
	unsigned char alphaRef = 0x60;
	unsigned char srcBlend = 0;
	unsigned char dstBlend = 0;
	float vertexOpacity = 1.0f;
	float overrideOpacity = 1.0f;
	float directional[6][4]{};
	float point[3][4]{};
	float ambientLight[4]{};
	float fog[4][4]{};
	float trackedFog[4][4]{};
	bool hasPointLight = false;
	char meshName[128]{};
};

struct SortedRetailEffectRange
{
	int baseVertex;
	unsigned minVertex;
	unsigned vertexCount;
	unsigned startIndex;
	unsigned polygonCount;
	unsigned vertexStride;
	const VertexFormatXYZNDUV2 *captureVertices;
	const std::uint32_t *captureIndices;
};

struct DX8SortSnapshot;

struct SortedRetailEffectRun
{
	RenderStateStruct &state;
	const SortedRetailEffectData &effect;
	SortedRetailEffectRange range;
	const DX8SortSnapshot &insertSnapshot;
};

using SortedEffectDraw = std::size_t (*)(std::span<const SortedRetailEffectRun> runs);

class SortingRendererClass
{
	static bool _EnableTriangleDraw;

	static void Flush_Sorting_Pool();
	static void Insert_To_Sorted_List(SortingNodeStruct* state);
	static void Insert_To_Sorting_Pool(SortingNodeStruct* state);
	static void Insert_Triangles_Impl(
		const SphereClass& bounding_sphere,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count,
		const SortedRetailEffectData* effect,
		bool mesh);

public:
	static void Set_Effect_Draw(SortedEffectDraw draw);
	static bool Insert_Mesh(const Render::InstanceDraw &draw, const SphereClass &bounds, const Render::ScissorRect &screen);
	static void Insert_Instance(const Render::SortNode &node, void *context, void (*draw)(void *, std::uint32_t));
	static void Ensure_Dynamic_Sorting_Capacity(unsigned vertexCount, unsigned indexCount);

	static void Insert_Triangles(
		const SphereClass& bounding_sphere,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);

	static void Insert_Mesh_Triangles(
		const SphereClass& world_bounds,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);

	static void Insert_Triangles_With_Effect(
		const SphereClass& bounding_sphere,
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count,
		const SortedRetailEffectData& effect);

	static void Insert_Triangles(
		unsigned short start_index,
		unsigned short polygon_count,
		unsigned short min_vertex_index,
		unsigned short vertex_count);

	static void Flush();
	static void Deinit();

	static void SetMinVertexBufferSize( unsigned val );

	static void _Enable_Triangle_Draw(bool enable) { _EnableTriangleDraw=enable; }
	static bool _Is_Triangle_Draw_Enabled() { return _EnableTriangleDraw; }
};
