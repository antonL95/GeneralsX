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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : ww3d                                                         *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/ww3d2/sortingrenderer.cpp                    $*
 *                                                                                             *
 *              Original Author:: Greg Hjelstrom                                               *
 *                                                                                             *
 *                       Author : Kenny Mitchell                                               *
 *                                                                                             *
 *                     $Modtime:: 06/27/02 1:27p                                              $*
 *                                                                                             *
 *                    $Revision:: 2                                                           $*
 *                                                                                             *
 * 06/26/02 KM Matrix name change to avoid MAX conflicts                                       *
 * 06/27/02 KM Changes to max texture stage caps																*
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#include "sortingrenderer.h"
#include "RenderInstanceBatches.h"
#include "RenderSortBatches.h"
#include "renderstats.h"
#include "polygonsortorder.h"
#include "sortprobe.h"
#include "dx8vertexbuffer.h"
#include "dx8indexbuffer.h"
#include "dx8wrapper.h"
#include "vertmaterial.h"
#include "texture.h"
#include "d3d8.h"
#include "d3dx8math.h"
#include "statistics.h"
#include <WWDebug/wwprofile.h>
#include <algorithm>
#include <cstdlib>
#include <list>
#include <unordered_map>
#include <vector>


bool SortingRendererClass::_EnableTriangleDraw=true;
static SortedEffectDraw sortedEffectDraw = nullptr;
static unsigned DEFAULT_SORTING_POLY_COUNT = 16384;	// (count * 3) must be less than 65536
static unsigned DEFAULT_SORTING_VERTEX_COUNT = 32768;	// count must be less than 65536

void SortingRendererClass::SetMinVertexBufferSize( unsigned val )
{
	DEFAULT_SORTING_VERTEX_COUNT = val;
	DEFAULT_SORTING_POLY_COUNT = val/2;	//typically have 2:1 vertex:triangle ratio.
}

struct ShortVectorIStruct
{
	unsigned short i;
	unsigned short j;
	unsigned short k;
};

struct TempIndexStruct
{
	ShortVectorIStruct tri;
	unsigned short idx;
	float z;
	float group;
	bool mesh;
};

// ----------------------------------------------------------------------------

class SortingNodeStruct
{
	W3DMPO_CODE(SortingNodeStruct)

public:
	RenderStateStruct sorting_state;

	float centre_depth;
	unsigned short start_index;			// First index used in the ib
	unsigned short polygon_count;			// Polygon count to process (3 indices = one polygon)
	unsigned short min_vertex_index;		// First index used in the vb
	unsigned short vertex_count;			// Number of vertices used in vb
	bool has_effect = false;
	bool mesh;
	DX8SortSnapshot insert_snapshot;
	SortedRetailEffectData effect_data;
	const VertexFormatXYZNDUV2* effect_vertices = nullptr;
};

typedef std::list<SortingNodeStruct*> SortingNodeStructList;
static SortingNodeStructList sorted_list;
static SortingNodeStructList unsorted_list;
static SortingNodeStructList clean_list;
static unsigned total_sorting_vertices;

static SortingNodeStruct* Get_Sorting_Struct()
{
	if (!clean_list.empty()) {
		SortingNodeStruct* state = clean_list.front();
		clean_list.pop_front();
		return state;
	}
	return W3DNEW SortingNodeStruct();
}

// ----------------------------------------------------------------------------
//
// Temporary arrays for the sorting system
//
// ----------------------------------------------------------------------------

static TempIndexStruct* temp_index_array;
static unsigned temp_index_array_count;

static TempIndexStruct* Get_Temp_Index_Array(unsigned count)
{
	if (count < DEFAULT_SORTING_POLY_COUNT)
		count = DEFAULT_SORTING_POLY_COUNT;
	if (count>temp_index_array_count) {
		delete[] temp_index_array;
		temp_index_array=W3DNEWARRAY TempIndexStruct[count];
		temp_index_array_count=count;
	}
	return temp_index_array;
}

// ----------------------------------------------------------------------------
//
// Insert triangles to the sorting system.
//
// ----------------------------------------------------------------------------

void SortingRendererClass::Set_Effect_Draw(SortedEffectDraw draw)
{
	sortedEffectDraw = draw;
}

void SortingRendererClass::Ensure_Dynamic_Sorting_Capacity(unsigned vertexCount, unsigned indexCount)
{
	if (DynamicVBAccessClass::Get_Sorting_Offset() + vertexCount >= 65536u ||
		DynamicIBAccessClass::Get_Sorting_Offset() + indexCount >= 65536u)
		Flush();
}

void SortingRendererClass::Insert_Triangles(
	const SphereClass& bounding_sphere,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	Insert_Triangles_Impl(bounding_sphere, start_index, polygon_count, min_vertex_index, vertex_count, nullptr, false);
}

void SortingRendererClass::Insert_Mesh_Triangles(
	const SphereClass& world_bounds,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	Insert_Triangles_Impl(world_bounds, start_index, polygon_count, min_vertex_index, vertex_count, nullptr, true);
}

void SortingRendererClass::Insert_Triangles_With_Effect(
	const SphereClass& bounding_sphere,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count,
	const SortedRetailEffectData& effect)
{
	Insert_Triangles_Impl(bounding_sphere, start_index, polygon_count, min_vertex_index, vertex_count, &effect, true);
}

void SortingRendererClass::Insert_Triangles_Impl(
	const SphereClass& bounding_sphere,
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count,
	const SortedRetailEffectData* effect,
	bool mesh)
{
	if (!WW3D::Is_Sorting_Enabled()) {
		DX8Wrapper::Draw_Sorted_Triangles(start_index, polygon_count, min_vertex_index, vertex_count,
			DX8Wrapper::Capture_Sort_Insert());
		return;
	}

	SNAPSHOT_SAY(("SortingRenderer::Insert(start_i: %d, polygons : %d, min_vi: %d, vertex_count: %d)",
		start_index,polygon_count,min_vertex_index,vertex_count));


	DX8_RECORD_SORTING_RENDER(polygon_count,vertex_count);

	SortingNodeStruct* state=Get_Sorting_Struct();

	DX8Wrapper::Get_Render_State(state->sorting_state);

 	WWASSERT(
		((state->sorting_state.index_buffer_type==BUFFER_TYPE_SORTING || state->sorting_state.index_buffer_type==BUFFER_TYPE_DYNAMIC_SORTING) &&
		(state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_SORTING || state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_DYNAMIC_SORTING)));


	if (SortProbe::enabled()) {
		const RenderStateStruct &rs = state->sorting_state;
		const TextureBaseClass *tex = rs.Textures[0];
		char key[512];
		std::snprintf(key, sizeof(key), "%s tex=%s src=%d dst=%d atest=%d dmask=%d%s",
			effect ? effect->meshName : "legacy", tex ? tex->Get_Texture_Name().str() : "none",
			static_cast<int>(rs.shader.Get_Src_Blend_Func()), static_cast<int>(rs.shader.Get_Dst_Blend_Func()),
			static_cast<int>(rs.shader.Get_Alpha_Test()), static_cast<int>(rs.shader.Get_Depth_Mask()),
			effect ? (effect->alphaBlend ? " fxblend" : " fxopaque") : "");
		SortProbe::record(key, polygon_count);
	}

	state->start_index=start_index;
	state->polygon_count=polygon_count;
	state->min_vertex_index=min_vertex_index;
	state->vertex_count=vertex_count;
	state->has_effect = effect != nullptr;
	state->mesh = mesh;
	state->insert_snapshot = DX8Wrapper::Capture_Sort_Insert();
	state->effect_vertices = nullptr;
	if (effect)
		state->effect_data = *effect;

	const bool has_bounds = bounding_sphere.Is_Valid();
	state->centre_depth = 0.0f;
	if (has_bounds)
	{
		const auto &view = reinterpret_cast<const D3DXMATRIX &>(state->sorting_state.view);
		const auto &world = reinterpret_cast<const D3DXMATRIX &>(state->sorting_state.world);
		const D3DXMATRIX to_view = mesh ? view : world * view;
		const D3DXVECTOR3 centre(bounding_sphere.Center.X, bounding_sphere.Center.Y, bounding_sphere.Center.Z);
		D3DXVECTOR4 transformed;
		D3DXVec3Transform(&transformed, &centre, &to_view);
		state->centre_depth = finitePolygonDepth(transformed.z);
	}
	if (mesh || has_bounds)
		Insert_To_Sorted_List(state);
	else
		unsorted_list.push_back(state);

#ifdef DEBUG_CRASHING
	SortingVertexBufferClass* vertex_buffer=static_cast<SortingVertexBufferClass*>(state->sorting_state.vertex_buffers[0]);
	WWASSERT(vertex_buffer);
	WWASSERT(state->vertex_count<=vertex_buffer->Get_Vertex_Count());

	unsigned short* indices=nullptr;
	SortingIndexBufferClass* index_buffer=static_cast<SortingIndexBufferClass*>(state->sorting_state.index_buffer);
	WWASSERT(index_buffer);
	indices=index_buffer->index_buffer;
	WWASSERT(indices);
	indices+=state->start_index;
	indices+=state->sorting_state.iba_offset;

	for (int i=0;i<state->polygon_count;++i) {
		unsigned short idx1=indices[i*3]-state->min_vertex_index;
		unsigned short idx2=indices[i*3+1]-state->min_vertex_index;
		unsigned short idx3=indices[i*3+2]-state->min_vertex_index;
		WWASSERT(idx1<state->vertex_count);
		WWASSERT(idx2<state->vertex_count);
		WWASSERT(idx3<state->vertex_count);
	}
#endif // DEBUG_CRASHING
}

// ----------------------------------------------------------------------------
//
// Insert triangles to the sorting system, with no bounding information.
//
// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_Triangles(
	unsigned short start_index,
	unsigned short polygon_count,
	unsigned short min_vertex_index,
	unsigned short vertex_count)
{
	Insert_Triangles(SphereClass(),start_index,polygon_count,min_vertex_index,vertex_count);
}

// ----------------------------------------------------------------------------
//
// Flush all sorting polygons.
//
// ----------------------------------------------------------------------------

void Release_Refs(SortingNodeStruct* state)
{
	int i;
	for (i=0;i<MAX_VERTEX_STREAMS;++i) {
		REF_PTR_RELEASE(state->sorting_state.vertex_buffers[i]);
	}
	REF_PTR_RELEASE(state->sorting_state.index_buffer);
	REF_PTR_RELEASE(state->sorting_state.material);
	for (i=0;i<DX8Wrapper::Get_Current_Caps()->Get_Max_Textures_Per_Pass();++i)
	{
		REF_PTR_RELEASE(state->sorting_state.Textures[i]);
	}
}

static unsigned overlapping_node_count;
static unsigned overlapping_polygon_count;
static unsigned overlapping_vertex_count;
static const unsigned MAX_OVERLAPPING_NODES=4096;
static SortingNodeStruct* overlapping_nodes[MAX_OVERLAPPING_NODES];

namespace
{

struct SortedMeshState
{
	Render::InstanceDraw draw;
	std::vector<std::uint8_t> vertexUniforms, pixelUniforms;
	std::size_t vertexSize, pixelSize;
};

struct SortedInstance
{
	std::size_t recordOffset;
	std::optional<std::uint32_t> palette;
};

struct SortedSystemDraw
{
	void *context;
	void (*draw)(void *, std::uint32_t);
	std::uint32_t payload;
};

constexpr std::uint32_t sortedSystemKey = UINT32_MAX;

std::vector<SortedSystemDraw> sortedSystems;
std::vector<SortedMeshState> sortedMeshStates;
std::vector<SortedInstance> sortedInstances;
std::vector<float> sortedRecords;
std::vector<Render::SortNode> sortedMeshNodes;
std::unordered_map<const Render::StaticMesh *, std::vector<std::uint32_t>> sortedMeshKeys;

bool Same_Mesh_Batch(const SortedMeshState &state, const Render::InstanceDraw &draw)
{
	const auto &a = state.draw;
	return a.firstIndex == draw.firstIndex && a.indexCount == draw.indexCount &&
		a.palette.has_value() == draw.palette.has_value() && state.vertexSize == draw.vertexInstance.size() &&
		state.pixelSize == draw.pixelInstance.size() && Render::Same_Mesh_Run_State(a.state, draw.state) &&
		std::ranges::equal(a.vertexUniforms, draw.vertexUniforms) &&
		std::ranges::equal(a.pixelUniforms, draw.pixelUniforms);
}

Render::InstanceDraw Sorted_Draw(std::uint32_t key, std::uint32_t payload)
{
	const auto &state = sortedMeshStates[key];
	const auto &instance = sortedInstances[payload];
	auto draw = state.draw;
	draw.palette = instance.palette;
	const auto records = std::span(sortedRecords).subspan(instance.recordOffset);
	draw.vertexInstance = records.first(state.vertexSize);
	draw.pixelInstance = records.subspan(state.vertexSize, state.pixelSize);
	return draw;
}

void Draw_Sorted_Mesh_Run(std::span<const Render::SortNode> nodes)
{
	static const bool strict = std::getenv("GENERALSX_TEST_STRICT_SORT_MESHES") != nullptr;
	if (strict)
	{
		for (const auto &node : nodes)
		{
			const auto draw = Sorted_Draw(node.key, node.payload);
			DX8Wrapper::Draw_Sorted_Instances(std::span(&draw, 1));
		}
		return;
	}

	D3DVIEWPORT8 viewport{};
	DX8Wrapper::_Get_D3D_Device8()->GetViewport(&viewport);
	const auto batches = Render::Join_Sorted(nodes, viewport.X + viewport.Width, viewport.Y + viewport.Height);
	std::vector<Render::InstanceDraw> draws;
	for (const auto &batch : batches)
	{
		draws.clear();
		for (const auto payload : batch.payloads)
			draws.push_back(Sorted_Draw(batch.key, payload));
		DX8Wrapper::Draw_Sorted_Instances(draws);
	}
}

void Draw_Sorted_Meshes(std::span<const Render::SortNode> nodes)
{
	if (!DX8Wrapper::_Is_Triangle_Draw_Enabled())
		return;
	std::size_t first = 0;
	for (std::size_t i = 0; i <= nodes.size(); ++i)
	{
		if (i < nodes.size() && nodes[i].key != sortedSystemKey)
			continue;
		if (i > first)
			Draw_Sorted_Mesh_Run(nodes.subspan(first, i - first));
		if (i < nodes.size())
		{
			const auto &system = sortedSystems[nodes[i].payload];
			DX8Wrapper::Flush_Mesh_Runs();
			system.draw(system.context, system.payload);
		}
		first = i + 1;
	}
}

void Clear_Sorted_Meshes()
{
	sortedSystems.clear();
	sortedMeshStates.clear();
	sortedInstances.clear();
	sortedRecords.clear();
	sortedMeshNodes.clear();
	sortedMeshKeys.clear();
}

}

bool SortingRendererClass::Insert_Mesh(const Render::InstanceDraw &draw, const SphereClass &bounds,
	const Render::ScissorRect &screen)
{
	if (!WW3D::Is_Sorting_Enabled() || !draw.mesh || !draw.state.pipeline || !draw.indexCount ||
		draw.firstIndex > draw.mesh->indexCount || draw.indexCount > draw.mesh->indexCount - draw.firstIndex)
		return false;

	Matrix4x4 view;
	DX8Wrapper::Get_Transform(D3DTS_VIEW, view);
	Vector4 center;
	Matrix4x4::Transform_Vector(view, bounds.Center, &center);
	const float depth = bounds.Is_Valid() ? finitePolygonDepth(center.Z) : 0.0f;
	auto &keys = sortedMeshKeys[draw.mesh];
	const auto match = std::find_if(keys.begin(), keys.end(), [&](std::uint32_t key) {
		return Same_Mesh_Batch(sortedMeshStates[key], draw);
	});
	const auto key = match == keys.end() ? static_cast<std::uint32_t>(sortedMeshStates.size()) : *match;
	if (match == keys.end())
	{
		keys.push_back(key);
		auto &state = sortedMeshStates.emplace_back(SortedMeshState{draw,
			{draw.vertexUniforms.begin(), draw.vertexUniforms.end()}, {draw.pixelUniforms.begin(), draw.pixelUniforms.end()},
			draw.vertexInstance.size(), draw.pixelInstance.size()});
		state.draw.vertexUniforms = state.vertexUniforms;
		state.draw.pixelUniforms = state.pixelUniforms;
		state.draw.vertexInstance = {};
		state.draw.pixelInstance = {};
		state.draw.ordered = false;
	}

	const auto payload = static_cast<std::uint32_t>(sortedInstances.size());
	sortedInstances.push_back({sortedRecords.size(), draw.palette});
	sortedRecords.insert(sortedRecords.end(), draw.vertexInstance.begin(), draw.vertexInstance.end());
	sortedRecords.insert(sortedRecords.end(), draw.pixelInstance.begin(), draw.pixelInstance.end());

	sortedMeshNodes.push_back({depth, key, screen, payload});
	return true;
}

void SortingRendererClass::Insert_Instance(const Render::SortNode &node, void *context, void (*draw)(void *, std::uint32_t))
{
	auto systemNode = node;
	systemNode.key = sortedSystemKey;
	systemNode.payload = static_cast<std::uint32_t>(sortedSystems.size());
	sortedSystems.push_back({context, draw, node.payload});
	sortedMeshNodes.push_back(systemNode);
}

// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_To_Sorted_List(SortingNodeStruct *state)
{
	for (SortingNodeStructList::iterator node = sorted_list.begin(); node != sorted_list.end(); ++node)
	{
		if (state->centre_depth > (*node)->centre_depth) {
			sorted_list.insert(node, state);
			return;
		}
	}

	sorted_list.push_back(state);
}

// ----------------------------------------------------------------------------

void SortingRendererClass::Insert_To_Sorting_Pool(SortingNodeStruct* state)
{
	if (overlapping_node_count>=MAX_OVERLAPPING_NODES) {
		Release_Refs(state);
		delete state;
		WWASSERT(0);
		return;
	}

	overlapping_nodes[overlapping_node_count]=state;
	overlapping_vertex_count+=state->vertex_count;
	overlapping_polygon_count+=state->polygon_count;
	overlapping_node_count++;
}

// ----------------------------------------------------------------------------
//static unsigned prevLight = 0xffffffff;

static void Apply_Render_State(RenderStateStruct& render_state)
{
	DX8Wrapper::Set_Shader(render_state.shader);

	DX8Wrapper::Set_Material(render_state.material);

	for (int i=0;i<DX8Wrapper::Get_Current_Caps()->Get_Max_Textures_Per_Pass();++i)
	{
		DX8Wrapper::Set_Texture(i,render_state.Textures[i]);
	}

	DX8Wrapper::_Set_DX8_Transform(D3DTS_WORLD,render_state.world);
	DX8Wrapper::_Set_DX8_Transform(D3DTS_VIEW,render_state.view);


	if (!render_state.material->Get_Lighting())
		return;	//no point changing lights if they are ignored.
  //prevLight = render_state.lightsHash;

	if (render_state.LightEnable[0]) {
		DX8Wrapper::Set_DX8_Light(0,&render_state.Lights[0]);
		if (render_state.LightEnable[1]) {
			DX8Wrapper::Set_DX8_Light(1,&render_state.Lights[1]);
			if (render_state.LightEnable[2]) {
				DX8Wrapper::Set_DX8_Light(2,&render_state.Lights[2]);
				if (render_state.LightEnable[3]) {
					DX8Wrapper::Set_DX8_Light(3,&render_state.Lights[3]);
				}
				else {
					DX8Wrapper::Set_DX8_Light(3,nullptr);
				}
			}
			else {
				DX8Wrapper::Set_DX8_Light(2,nullptr);
			}
		}
		else {
			DX8Wrapper::Set_DX8_Light(1,nullptr);
		}
	}
	else {
		DX8Wrapper::Set_DX8_Light(0,nullptr);
	}


}

// ----------------------------------------------------------------------------

void SortingRendererClass::Flush_Sorting_Pool()
{
	if (SortProbe::enabled())
		SortProbe::flush();
	std::stable_sort(sortedMeshNodes.begin(), sortedMeshNodes.end(),
		[](const auto &a, const auto &b) { return a.depth < b.depth; });
	if (!overlapping_node_count)
	{
		Draw_Sorted_Meshes(sortedMeshNodes);
		Clear_Sorted_Meshes();
		return;
	}

	SNAPSHOT_SAY(("SortingSystem - Flush"));

	// Fill dynamic index buffer with sorting index buffer vertices
	TempIndexStruct* tis=Get_Temp_Index_Array(overlapping_polygon_count);

	unsigned vertexAllocCount = overlapping_vertex_count;
	if (DynamicVBAccessClass::Get_Default_Vertex_Count() < DEFAULT_SORTING_VERTEX_COUNT)
		vertexAllocCount = DEFAULT_SORTING_VERTEX_COUNT;	//make sure that we force the DX8 dynamic vertex buffer to maximum size
	if (overlapping_vertex_count > vertexAllocCount)
		vertexAllocCount = overlapping_vertex_count;
	WWASSERT(DEFAULT_SORTING_VERTEX_COUNT == 1 || vertexAllocCount <= DEFAULT_SORTING_VERTEX_COUNT);
	DynamicVBAccessClass dyn_vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,vertexAllocCount/*overlapping_vertex_count*/);
	{
		DynamicVBAccessClass::WriteLockClass lock(&dyn_vb_access);
		VertexFormatXYZNDUV2* dest_verts=(VertexFormatXYZNDUV2 *)lock.Get_Formatted_Vertex_Array();

		unsigned polygon_array_offset=0;
		unsigned vertex_array_offset=0;
		for (unsigned node_id=0;node_id<overlapping_node_count;++node_id) {
			SortingNodeStruct* state=overlapping_nodes[node_id];
			VertexFormatXYZNDUV2* src_verts=nullptr;
			SortingVertexBufferClass* vertex_buffer=static_cast<SortingVertexBufferClass*>(state->sorting_state.vertex_buffers[0]);
			WWASSERT(vertex_buffer);
			src_verts=vertex_buffer->VertexBuffer;
			WWASSERT(src_verts);
			src_verts+=state->sorting_state.vba_offset;
			src_verts+=state->sorting_state.index_base_offset;
			src_verts+=state->min_vertex_index;
			state->effect_vertices = src_verts;

			// If you have a crash in here and "dest_verts" points to illegal memory area,
			// it is because D3D is in illegal state, and the only known cure is rebooting.
			// This illegal state is usually caused by Quake3-engine powered games such as MOHAA.
			memcpy(dest_verts, src_verts, sizeof(VertexFormatXYZNDUV2)*state->vertex_count);
			dest_verts += state->vertex_count;

			D3DXMATRIX d3d_mtx=(D3DXMATRIX&)state->sorting_state.world*(D3DXMATRIX&)state->sorting_state.view;
			const Matrix4x4& mtx=(const Matrix4x4&)d3d_mtx;

			unsigned short* indices=nullptr;
			SortingIndexBufferClass* index_buffer=static_cast<SortingIndexBufferClass*>(state->sorting_state.index_buffer);
			WWASSERT(index_buffer);
			indices=index_buffer->index_buffer;
			WWASSERT(indices);
			indices+=state->start_index;
			indices+=state->sorting_state.iba_offset;

			if (mtx[0][2] == 0.0f && mtx[1][2] == 0.0f && mtx[3][2] == 0.0f && mtx[2][2] == 1.0f) {
				// The common case for particle systems.
				for (int i=0;i<state->polygon_count;++i) {
					unsigned short idx1=indices[i*3]-state->min_vertex_index;
					unsigned short idx2=indices[i*3+1]-state->min_vertex_index;
					unsigned short idx3=indices[i*3+2]-state->min_vertex_index;
					WWASSERT(idx1<state->vertex_count);
					WWASSERT(idx2<state->vertex_count);
					WWASSERT(idx3<state->vertex_count);
					const VertexFormatXYZNDUV2 *v1 = src_verts + idx1;
					const VertexFormatXYZNDUV2 *v2 = src_verts + idx2;
					const VertexFormatXYZNDUV2 *v3 = src_verts + idx3;
					unsigned array_index=i+polygon_array_offset;
					WWASSERT(array_index<overlapping_polygon_count);
					TempIndexStruct *tis_ptr = tis + array_index;
					tis_ptr->tri.i = idx1 + vertex_array_offset;
					tis_ptr->tri.j = idx2 + vertex_array_offset;
					tis_ptr->tri.k = idx3 + vertex_array_offset;
					tis_ptr->idx = node_id;
					tis_ptr->z = finitePolygonDepth((v1->z + v2->z + v3->z)/3.0f);
					tis_ptr->mesh = state->mesh;
					tis_ptr->group = state->mesh ? state->centre_depth : tis_ptr->z;
					DEBUG_ASSERTCRASH((! _isnan(tis_ptr->z) && _finite(tis_ptr->z)), ("Triangle has invalid center"));
				}
			} else {
				for (int i=0;i<state->polygon_count;++i) {
					unsigned short idx1=indices[i*3]-state->min_vertex_index;
					unsigned short idx2=indices[i*3+1]-state->min_vertex_index;
					unsigned short idx3=indices[i*3+2]-state->min_vertex_index;
					WWASSERT(idx1<state->vertex_count);
					WWASSERT(idx2<state->vertex_count);
					WWASSERT(idx3<state->vertex_count);
					const VertexFormatXYZNDUV2 *v1 = src_verts + idx1;
					const VertexFormatXYZNDUV2 *v2 = src_verts + idx2;
					const VertexFormatXYZNDUV2 *v3 = src_verts + idx3;
					unsigned array_index=i+polygon_array_offset;
					WWASSERT(array_index<overlapping_polygon_count);
					TempIndexStruct *tis_ptr = tis + array_index;
					tis_ptr->tri.i = idx1 + vertex_array_offset;
					tis_ptr->tri.j = idx2 + vertex_array_offset;
					tis_ptr->tri.k = idx3 + vertex_array_offset;
					tis_ptr->idx = node_id;
					tis_ptr->z = finitePolygonDepth((mtx[0][2]*(v1->x + v2->x + v3->x) +
												mtx[1][2]*(v1->y + v2->y + v3->y) +
												mtx[2][2]*(v1->z + v2->z + v3->z))/3.0f + mtx[3][2]);
					tis_ptr->mesh = state->mesh;
					tis_ptr->group = state->mesh ? state->centre_depth : tis_ptr->z;
					DEBUG_ASSERTCRASH((! _isnan(tis_ptr->z) && _finite(tis_ptr->z)), ("Triangle has invalid center"));
				}
			}

			state->min_vertex_index=vertex_array_offset;

			polygon_array_offset+=state->polygon_count;
			vertex_array_offset+=state->vertex_count;
		}
	}

	RenderStats::add(RenderStats::instance().sortCalls);
	RenderStats::add(RenderStats::instance().sortedPolygons, overlapping_polygon_count);
	sortPolygonsBackToFront(tis, tis + overlapping_polygon_count);
	const bool captureEffects = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") != nullptr;
	const bool batchEffects = !captureEffects && std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS") == nullptr;
	std::vector<std::uint32_t> captureIndices;
	std::vector<SortedRetailEffectRun> effectRuns;
	std::vector<Render::SortRun> mixed;
	if (!sortedMeshNodes.empty())
	{
		std::vector<Render::SortTriangle> triangles;
		triangles.reserve(overlapping_polygon_count);
		for (unsigned i = 0; i < overlapping_polygon_count; ++i)
			triangles.push_back({tis[i].group, tis[i].idx});
		mixed = Render::Slice_Sorted_Triangles(sortedMeshNodes, triangles);
	}
	if (!overlapping_polygon_count)
		Draw_Sorted_Meshes(sortedMeshNodes);
	std::size_t nextRun = 0;

	// TheSuperHackers @fix stephanmeesters 10/06/2026
	// Split rendering into chunks to prevent a crash when exceeding the 16-bit index buffer limit.
	constexpr const unsigned MAX_INDEX_CHUNK = 65535;
	unsigned chunkOffset = 0;
	while (chunkOffset < overlapping_polygon_count)
	{
		unsigned chunkCount = overlapping_polygon_count - chunkOffset;
		if (chunkCount * 3 > MAX_INDEX_CHUNK) {
			chunkCount = MAX_INDEX_CHUNK / 3;
		}
		const unsigned chunkEnd = chunkOffset + chunkCount;

		DynamicIBAccessClass dyn_ib_access(BUFFER_TYPE_DYNAMIC_DX8,chunkCount*3);
		{
			DynamicIBAccessClass::WriteLockClass lock(&dyn_ib_access);
			ShortVectorIStruct* sorted_polygon_index_array=(ShortVectorIStruct*)lock.Get_Index_Array();

			for (unsigned a=0;a<chunkCount;++a) {
				sorted_polygon_index_array[a]=tis[chunkOffset + a].tri;
			}
		}

		// Set index buffer and render!

		DX8Wrapper::Set_Index_Buffer(dyn_ib_access,0); // Override with this buffer (do something to prevent need for this!)
		DX8Wrapper::Set_Vertex_Buffer(dyn_vb_access); // Override with this buffer (do something to prevent need for this!)

		DX8Wrapper::Apply_Render_State_Changes();

		const auto renderLegacy = [&](RenderStateStruct &state, const SortedRetailEffectRange &range,
			const DX8SortSnapshot &insertSnapshot) {
			Apply_Render_State(state);
			DX8Wrapper::Draw_Sorted_Triangles(range.startIndex - dyn_ib_access.IndexBufferOffset,
				range.polygonCount, range.minVertex, range.vertexCount, insertSnapshot);
		};
		const auto flushEffectRuns = [&] {
			std::span<const SortedRetailEffectRun> pending(effectRuns);
			while (!pending.empty()) {
				const auto drawn = sortedEffectDraw(pending);
				if (drawn) {
					pending = pending.subspan(drawn);
				} else {
					renderLegacy(pending.front().state, pending.front().range, pending.front().insertSnapshot);
					pending = pending.subspan(1);
				}
			}
			effectRuns.clear();
		};

		auto renderNodeRun = [&](unsigned startIndex, unsigned countToRender, unsigned runNodeId) {
			SortingNodeStruct* state = overlapping_nodes[runNodeId];
			SortedRetailEffectRange range{
				dyn_vb_access.VertexBufferOffset, state->min_vertex_index, state->vertex_count,
				dyn_ib_access.IndexBufferOffset + startIndex * 3, countToRender, sizeof(VertexFormatXYZNDUV2),
				nullptr, nullptr};
			if (state->has_effect && sortedEffectDraw && DX8Wrapper::_Is_Triangle_Draw_Enabled()) {
				if (batchEffects) {
					effectRuns.push_back({state->sorting_state, state->effect_data, range, state->insert_snapshot});
					return;
				}
				if (captureEffects) {
					captureIndices.resize(countToRender * 3);
					for (unsigned a = 0; a < countToRender; ++a) {
						const ShortVectorIStruct& tri = tis[chunkOffset + startIndex + a].tri;
						captureIndices[a * 3 + 0] = tri.i - state->min_vertex_index;
						captureIndices[a * 3 + 1] = tri.j - state->min_vertex_index;
						captureIndices[a * 3 + 2] = tri.k - state->min_vertex_index;
					}
					range.captureVertices = state->effect_vertices;
					range.captureIndices = captureIndices.data();
				}
				const SortedRetailEffectRun captureRun{state->sorting_state, state->effect_data, range, state->insert_snapshot};
				if (sortedEffectDraw({&captureRun, 1}))
					return;
			}
			flushEffectRuns();
			renderLegacy(state->sorting_state, range, state->insert_snapshot);
		};

		if (!mixed.empty())
		{
			while (nextRun < mixed.size())
			{
				const auto &run = mixed[nextRun];
				if (run.kind == Render::SortRunKind::Mesh)
				{
					const auto first = run.first;
					while (nextRun < mixed.size() && mixed[nextRun].kind == Render::SortRunKind::Mesh)
						++nextRun;
					const auto end = mixed[nextRun - 1].first + 1;
					flushEffectRuns();
					Draw_Sorted_Meshes(std::span(sortedMeshNodes).subspan(first, end - first));
					continue;
				}
				if (run.first >= chunkEnd)
					break;
				const auto first = std::max<std::size_t>(run.first, chunkOffset);
				const auto end = std::min<std::size_t>(run.first + run.count, chunkEnd);
				renderNodeRun(static_cast<unsigned>(first - chunkOffset), static_cast<unsigned>(end - first), tis[first].idx);
				if (end < run.first + run.count)
					break;
				++nextRun;
			}
			flushEffectRuns();
			chunkOffset = chunkEnd;
			continue;
		}

		unsigned count_to_render=1;
		unsigned start_index=0;
		unsigned node_id=tis[chunkOffset].idx;
		for (unsigned i=chunkOffset + 1;i<chunkEnd;++i) {
			if (node_id!=tis[i].idx) {
				renderNodeRun(start_index, count_to_render, node_id);
				count_to_render=0;
				start_index=i - chunkOffset;
				node_id=tis[i].idx;
			}
			count_to_render++;
		}

		if (count_to_render)
			renderNodeRun(start_index, count_to_render, node_id);
		flushEffectRuns();

		chunkOffset += chunkCount;
	}
	Clear_Sorted_Meshes();

	// Release all references and return nodes back to the clean list for the frame...
	for (unsigned node_id=0;node_id<overlapping_node_count;++node_id) {
		SortingNodeStruct* state=overlapping_nodes[node_id];
		Release_Refs(state);
		clean_list.push_front(state);
	}
	overlapping_node_count=0;
	overlapping_polygon_count=0;
	overlapping_vertex_count=0;

	SNAPSHOT_SAY(("SortingSystem - Done flushing"));

}

// ----------------------------------------------------------------------------

void SortingRendererClass::Flush()
{
	WWPROFILE("SortingRenderer::Flush");
	DX8Wrapper::Flush_Mesh_Runs();
	Matrix4x4 old_view;
	Matrix4x4 old_world;
	DX8Wrapper::Get_Transform(D3DTS_VIEW,old_view);
	DX8Wrapper::Get_Transform(D3DTS_WORLD,old_world);

	// TheSuperHackers @perf stephanmeesters 04/07/2026
	// Splice nodes that have no bounding information (Z=0.0) at the correct location into the sorted list.
	SortingNodeStructList::iterator node = sorted_list.begin();
	while (node != sorted_list.end() && (*node)->centre_depth > 0.0f) {
		++node;
	}
	sorted_list.splice(node, unsorted_list);

	while (!sorted_list.empty()) {
		SortingNodeStruct* state = sorted_list.front();
		sorted_list.pop_front();

		if ((state->sorting_state.index_buffer_type==BUFFER_TYPE_SORTING || state->sorting_state.index_buffer_type==BUFFER_TYPE_DYNAMIC_SORTING) &&
			(state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_SORTING || state->sorting_state.vertex_buffer_types[0]==BUFFER_TYPE_DYNAMIC_SORTING)) {
			Insert_To_Sorting_Pool(state);
		}
		else {
			DX8Wrapper::Set_Render_State(state->sorting_state);
			DX8Wrapper::Draw_Sorted_Triangles(state->start_index, state->polygon_count, state->min_vertex_index,
				state->vertex_count, state->insert_snapshot);
			DX8Wrapper::Release_Render_State();
			Release_Refs(state);
			clean_list.push_front(state);
		}
	}

	bool old_enable=DX8Wrapper::_Is_Triangle_Draw_Enabled();
	DX8Wrapper::_Enable_Triangle_Draw(_EnableTriangleDraw);
	Flush_Sorting_Pool();
	DX8Wrapper::_Enable_Triangle_Draw(old_enable);

	DX8Wrapper::Set_Index_Buffer(nullptr,0);
	DX8Wrapper::Set_Vertex_Buffer(nullptr);
	total_sorting_vertices=0;

	DynamicIBAccessClass::_Reset(false);
	DynamicVBAccessClass::_Reset(false);


	DX8Wrapper::Set_Transform(D3DTS_VIEW,old_view);
	DX8Wrapper::Set_Transform(D3DTS_WORLD,old_world);

}

// ----------------------------------------------------------------------------

void SortingRendererClass::Deinit()
{
	Clear_Sorted_Meshes();
	//
	//	Flush the sorted list
	//
	while (!sorted_list.empty()) {
		delete sorted_list.front();
		sorted_list.pop_front();
	}

	//
	//	Flush the unsorted list
	//
	while (!unsorted_list.empty()) {
		delete unsorted_list.front();
		unsorted_list.pop_front();
	}

	//
	//	Flush the clean list
	//
	while (!clean_list.empty()) {
		delete clean_list.front();
		clean_list.pop_front();
	}

	delete[] temp_index_array;
	temp_index_array=nullptr;
	temp_index_array_count=0;
}
