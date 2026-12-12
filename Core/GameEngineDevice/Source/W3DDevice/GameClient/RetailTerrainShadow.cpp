#include "W3DDevice/GameClient/RetailTerrainShadow.h"

#include "Common/GlobalData.h"
#include "Common/RetailINIStartup.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameClient/Snow.h"
#include "GameLogic/GameLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/RetailEffectCapture.h"
#include "W3DDevice/GameClient/RetailEffectDraw.h"
#include "W3DDevice/GameClient/W3DLayerShadows.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/scene.h"
#include "WW3D2/fixedfunctioncapture.h"
#include "WWMath/matrix3d.h"
#include "d3dx8math.h"

#include <algorithm>
#include <bit>
#include "WW3D2/renderstats.h"
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

RetailTerrainShadow *TheRetailTerrainShadow = nullptr;

namespace
{
constexpr auto ShadowDepthFloat = static_cast<D3DFORMAT>(114);
constexpr DWORD CasterFvf = D3DFVF_XYZRHW | D3DFVF_TEX2;
constexpr unsigned MaxBatchVertices = 65535;
constexpr unsigned MaxBatchIndices = 262144;

struct ShadowTrace
{
	unsigned sequence = 0;
	unsigned props = 0;
	unsigned trees = 0;
	unsigned treeCutouts = 0;
	unsigned failures = 0;
	unsigned casterStage1Mismatches = 0;
	uint32_t treeHash = 2166136261u;
};

ShadowTrace shadowTrace;

bool tracingShadows()
{
	static const bool enabled = std::getenv("GENERALSX_TRACE_RETAIL_SHADOWS") != nullptr;
	return enabled;
}

const DWORD DepthShader[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000005, 0x83010001, 0x80000000, 0xa0000000,
	0x00000005, 0x83010001, 0x80000001, 0xa0000000,
	0x00000005, 0x82010001, 0x80000001, 0xa0550000,
	0x00000013, 0x80020000, 0x80000001,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0xa0000000,
	0x0000ffff
};

const DWORD CutoutDepthShader[] = {
	0xffff0104,
	0x00000040, 0x80070000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000005, 0x83010002, 0x80000000, 0xa0000000,
	0x00000005, 0x83010002, 0x80000002, 0xa0000000,
	0x00000005, 0x82010002, 0x80000002, 0xa0550000,
	0x00000013, 0x80020000, 0x80000002,
	0x00000004, 0x80010000, 0x80550000, 0xa0aa0000, 0x80000000,
	0x00000001, 0x80080000, 0x80ff0001,
	0x0000ffff
};

const DWORD ReceiveShader[] = {
	0xffff0104,
	0x00000040, 0x80070004, 0xb0e40000,
	0x00000042, 0x800f0000, 0xb0e40000,
	0x00000042, 0x800f0001, 0xb0e40001,
	0x00000042, 0x800f0002, 0xb0e40002,
	0x00000042, 0x800f0003, 0xb0e40003,
	0x00000005, 0x80030005, 0x80e40004, 0xa0000002,
	0x00000013, 0x80030005, 0x80e40005,
	0x00000003, 0x80040004, 0x80aa0004, 0xa0550000,
	0x00000004, 0x80010000, 0x80550000, 0xa0000000, 0x80000000,
	0x00000004, 0x80010001, 0x80550001, 0xa0000000, 0x80000001,
	0x00000004, 0x80010002, 0x80550002, 0xa0000000, 0x80000002,
	0x00000004, 0x80010003, 0x80550003, 0xa0000000, 0x80000003,
	0x00000003, 0x80010000, 0x80aa0004, 0x80000000,
	0x00000003, 0x80010001, 0x80aa0004, 0x80000001,
	0x00000003, 0x80010002, 0x80aa0004, 0x80000002,
	0x00000003, 0x80010003, 0x80aa0004, 0x80000003,
	0x0000fffd,
	0x00000058, 0x80010000, 0x80000000, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010001, 0x80000001, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010002, 0x80000002, 0xa0aa0000, 0xa0ff0000,
	0x00000058, 0x80010003, 0x80000003, 0xa0aa0000, 0xa0ff0000,
	0x00000012, 0x80010000, 0x80000005, 0x80000001, 0x80000000,
	0x00000012, 0x80010002, 0x80000005, 0x80000003, 0x80000002,
	0x00000012, 0x80010000, 0x80550005, 0x80000002, 0x80000000,
	0x00000004, 0x80070000, 0x80000000, 0xa0e40001, 0xa0ff0001,
	0x0000ffff
};

void setStage(Int stage, D3DTEXTUREADDRESS address, D3DTEXTUREFILTERTYPE filter)
{
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSU, address);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_ADDRESSV, address);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MINFILTER, filter);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MAGFILTER, filter);
	DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_MIPFILTER, D3DTEXF_NONE);
}

RGBColor terrainLightWithoutSun()
{
	const auto &ambient = TheGlobalData->m_terrainAmbient[0];
	RGBColor fill = ambient;
	RGBColor sun = {};
	for (Int i = 0; i < std::min(TheGlobalData->m_numGlobalLights, Int(MAX_GLOBAL_LIGHTS)); ++i)
	{
		const Real facing = std::clamp(-TheGlobalData->m_terrainLightPos[i].z, 0.0f, 1.0f);
		const auto &diffuse = TheGlobalData->m_terrainDiffuse[i];
		auto &contribution = i == 0 ? sun : fill;
		contribution.red += diffuse.red * facing;
		contribution.green += diffuse.green * facing;
		contribution.blue += diffuse.blue * facing;
	}
	const auto ratio = [](Real fill, Real sun)
	{
		const Real total = fill + sun;
		return total > 0 ? std::clamp(fill / total, 0.0f, 1.0f) : 1.0f;
	};
	return {ratio(fill.red, sun.red), ratio(fill.green, sun.green), ratio(fill.blue, sun.blue)};
}
}

RetailTerrainShadow::RetailTerrainShadow()
{
	DX8Wrapper::AddCleanupHook(this);
}

RetailTerrainShadow::~RetailTerrainShadow()
{
	DX8Wrapper::RemoveCleanupHook(this);
	ReleaseResources();
}

void RetailTerrainShadow::ReleaseResources()
{
	m_ready = false;
	m_floatDepth = false;
	m_size = 0;
	m_vbOffset = 0;
	m_ibOffset = 0;
	m_opaque.vertices.clear();
	m_opaque.indices.clear();
	releaseCutoutTextures();
	if (m_ib) { m_ib->Release(); m_ib = nullptr; }
	if (m_vb) { m_vb->Release(); m_vb = nullptr; }
	if (m_depth) { m_depth->Release(); m_depth = nullptr; }
	if (m_surface) { m_surface->Release(); m_surface = nullptr; }
	if (m_texture) { m_texture->Release(); m_texture = nullptr; }
	if (auto *device = DX8Wrapper::_Get_D3D_Device8())
	{
		if (m_depthShader) device->DeletePixelShader(m_depthShader);
		if (m_cutoutShader) device->DeletePixelShader(m_cutoutShader);
		if (m_receiveShader) device->DeletePixelShader(m_receiveShader);
	}
	m_depthShader = m_cutoutShader = m_receiveShader = 0;
}

void RetailTerrainShadow::ReAcquireResources()
{
	m_ready = false;
}

bool RetailTerrainShadow::prepare(Int size)
{
	if (m_size == size)
		return m_texture && m_surface && m_depth && m_vb && m_ib && m_depthShader && m_cutoutShader && m_receiveShader;

	ReleaseResources();
	m_size = size;
	auto *device = DX8Wrapper::_Get_D3D_Device8();
	const auto createDepthMap = [&](D3DFORMAT format) {
		if (FAILED(device->CreateTexture(size, size, 1, D3DUSAGE_RENDERTARGET, format, D3DPOOL_DEFAULT, &m_texture)))
			return false;
		DX8Wrapper::Texture_Created(m_texture);
		DX8Wrapper::Texture_Named(m_texture, "terrain-shadow");
		return true;
	};
	m_floatDepth = DX8Wrapper::Get_Effect_Device9() && createDepthMap(ShadowDepthFloat);
	return (m_floatDepth || createDepthMap(D3DFMT_A8R8G8B8)) && SUCCEEDED(m_texture->GetSurfaceLevel(0, &m_surface)) &&
		SUCCEEDED(device->CreateDepthStencilSurface(size, size, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, &m_depth)) &&
		SUCCEEDED(device->CreateVertexBuffer(MaxBatchVertices * sizeof(CasterVertex),
			D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, CasterFvf, D3DPOOL_DEFAULT, &m_vb)) &&
		SUCCEEDED(device->CreateIndexBuffer(MaxBatchIndices * sizeof(std::uint16_t),
			D3DUSAGE_DYNAMIC | D3DUSAGE_WRITEONLY, D3DFMT_INDEX16, D3DPOOL_DEFAULT, &m_ib)) &&
		SUCCEEDED(device->CreatePixelShader(DepthShader, &m_depthShader)) &&
		SUCCEEDED(device->CreatePixelShader(CutoutDepthShader, &m_cutoutShader)) &&
		SUCCEEDED(device->CreatePixelShader(ReceiveShader, &m_receiveShader));
}

void RetailTerrainShadow::project(const Vector3 &position, Vector3 &coord) const
{
	const Vector3 delta = position - m_centre;
	coord.Set(0.5f + Vector3::Dot_Product(delta, m_right) / m_width,
		0.5f - Vector3::Dot_Product(delta, m_up) / m_height,
		0.5f + Vector3::Dot_Product(delta, m_ray) / m_viewDistance);
}

bool RetailTerrainShadow::contains(const Vector3 &position, Real radius) const
{
	Vector3 p;
	project(position, p);
	return std::abs(p.X - 0.5f) <= 0.5f + radius / m_width && std::abs(p.Y - 0.5f) <= 0.5f + radius / m_height &&
		std::abs(p.Z - 0.5f) <= 0.5f + radius / m_viewDistance;
}

Int RetailTerrainShadow::fitToView(const CameraClass &camera, Real floor)
{
	Real nearDistance = 0.0f;
	Real farDistance = 0.0f;
	camera.Get_Clip_Planes(nearDistance, farDistance);
	if (!(farDistance > nearDistance))
		return -1;
	const Real reach = std::clamp((std::min(farDistance, m_viewDistance) - nearDistance) / (farDistance - nearDistance),
		0.0f, 1.0f);
	const Vector3 *corners = camera.Get_Frustum_Corners();
	Vector3 points[8];
	Int clipped = 0;
	for (Int i = 0; i < 4; ++i)
	{
		const Vector3 &nearCorner = corners[i];
		Vector3 farCorner = nearCorner + (corners[i + 4] - nearCorner) * reach;
		if (nearCorner.Z > floor && farCorner.Z < floor)
		{
			farCorner = nearCorner + (farCorner - nearCorner) * ((nearCorner.Z - floor) / (nearCorner.Z - farCorner.Z));
			++clipped;
		}
		points[i] = nearCorner;
		points[i + 4] = farCorner;
	}
	Real lowX = FLT_MAX, highX = -FLT_MAX, lowY = FLT_MAX, highY = -FLT_MAX, farDepth = -FLT_MAX;
	for (const Vector3 &point : points)
	{
		const Real x = Vector3::Dot_Product(point, m_right);
		const Real y = Vector3::Dot_Product(point, m_up);
		lowX = std::min(lowX, x);
		highX = std::max(highX, x);
		lowY = std::min(lowY, y);
		highY = std::max(highY, y);
		farDepth = std::max(farDepth, Vector3::Dot_Product(point, m_ray));
	}
	const Real border = Real(m_size) / Real(m_size - 2);
	const Real width = std::min((highX - lowX) * border, m_viewDistance);
	const Real height = std::min((highY - lowY) * border, m_viewDistance);
	if (!(width >= 1.0f && height >= 1.0f))
		return -1;
	m_width = width;
	m_height = height;
	m_centre = m_right * ((lowX + highX) * 0.5f) + m_up * ((lowY + highY) * 0.5f) +
		m_ray * (farDepth - 0.5f * m_viewDistance);
	if (tracingShadows())
		traceFit(corners);
	return clipped;
}

void RetailTerrainShadow::traceFit(const Vector3 *corners) const
{
	for (Int i = 0; i < 8; ++i)
		std::fprintf(stderr, "[Retail Shadow] frustum=%u corner=%d world=(%.1f,%.1f,%.1f)\n", shadowTrace.sequence + 1, i,
			corners[i].X, corners[i].Y, corners[i].Z);
	if (!TheTerrainRenderObject)
		return;
	for (Int i = 0; i < 4; ++i)
	{
		const Vector3 step = (corners[i + 4] - corners[i]) * (1.0f / 4096.0f);
		Vector3 point = corners[i];
		Int n = 0;
		while (n < 4096 && point.Z > TheTerrainRenderObject->getHeightMapHeight(point.X, point.Y, nullptr))
		{
			point += step;
			++n;
		}
		Vector3 coord;
		project(point, coord);
		std::fprintf(stderr, "[Retail Shadow] frustum=%u screen=%d hit=%d ground=(%.1f,%.1f,%.1f) coord=(%.4f,%.4f,%.4f)\n",
			shadowTrace.sequence + 1, i, n < 4096, point.X, point.Y, point.Z, coord.X, coord.Y, coord.Z);
	}
}

RetailTerrainShadow::CasterBatch &RetailTerrainShadow::cutoutBatch(IDirect3DTexture8 *texture)
{
	for (std::size_t i = 0; i < m_activeCutouts; ++i)
		if (m_cutouts[i].texture == texture)
			return m_cutouts[i].geometry;
	if (m_activeCutouts == m_cutouts.size())
		m_cutouts.emplace_back();
	auto &bucket = m_cutouts[m_activeCutouts++];
	bucket.texture = texture;
	texture->AddRef();
	bucket.geometry.vertices.clear();
	bucket.geometry.indices.clear();
	return bucket.geometry;
}

void RetailTerrainShadow::releaseCutoutTextures()
{
	for (std::size_t i = 0; i < m_activeCutouts; ++i)
	{
		if (m_cutouts[i].texture)
		{
			m_cutouts[i].texture->Release();
			m_cutouts[i].texture = nullptr;
		}
		m_cutouts[i].geometry.vertices.clear();
		m_cutouts[i].geometry.indices.clear();
	}
	m_activeCutouts = 0;
}

void RetailTerrainShadow::flushBatch(IDirect3DDevice8 *device, IDirect3DTexture8 *cutout, CasterBatch &batch)
{
	const auto vertexCount = static_cast<unsigned>(batch.vertices.size());
	const auto indexCount = static_cast<unsigned>(batch.indices.size());
	if (!vertexCount || !indexCount)
	{
		batch.vertices.clear();
		batch.indices.clear();
		return;
	}
	if (m_layerCasters)
		m_layerCasters->Queue_Casters(std::as_bytes(std::span(batch.vertices)), std::as_bytes(std::span(batch.indices)),
			Render::IndexFormat::UInt16, cutout);

	if (m_vbOffset + vertexCount > MaxBatchVertices)
		m_vbOffset = 0;
	if (m_ibOffset + indexCount > MaxBatchIndices)
		m_ibOffset = 0;

	const DWORD vbFlags = m_vbOffset == 0 ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE;
	const DWORD ibFlags = m_ibOffset == 0 ? D3DLOCK_DISCARD : D3DLOCK_NOOVERWRITE;
	const UINT vbBytes = vertexCount * sizeof(CasterVertex);
	const UINT ibBytes = indexCount * sizeof(std::uint16_t);

	BYTE *vbDest = nullptr;
	BYTE *ibDest = nullptr;
	HRESULT result = m_vb->Lock(m_vbOffset * sizeof(CasterVertex), vbBytes, &vbDest, vbFlags);
	if (SUCCEEDED(result))
	{
		std::memcpy(vbDest, batch.vertices.data(), vbBytes);
		result = m_vb->Unlock();
	}
	if (SUCCEEDED(result))
	{
		result = m_ib->Lock(m_ibOffset * sizeof(std::uint16_t), ibBytes, &ibDest, ibFlags);
		if (SUCCEEDED(result))
		{
			std::memcpy(ibDest, batch.indices.data(), ibBytes);
			result = m_ib->Unlock();
		}
	}

	if (SUCCEEDED(result))
	{
		device->SetTexture(1, cutout);
		device->SetPixelShader(cutout ? m_cutoutShader : m_depthShader);
		device->SetRenderState(D3DRS_ALPHATESTENABLE, cutout != nullptr);
		if (tracingShadows())
		{
			DWORD coordIndex = 0, transformFlags = 0;
			const HRESULT coordResult = device->GetTextureStageState(1, D3DTSS_TEXCOORDINDEX, &coordIndex);
			const HRESULT transformResult = device->GetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, &transformFlags);
			if (FAILED(coordResult) || FAILED(transformResult) || coordIndex != 1 || transformFlags != D3DTTFF_DISABLE)
			{
				++shadowTrace.casterStage1Mismatches;
				if (shadowTrace.casterStage1Mismatches == 1)
					std::fprintf(stderr, "[Retail Shadow] bad caster stage 1 pass=%u game=%u coord=%u texTransform=%u\n",
						shadowTrace.sequence, m_preparedFrame, static_cast<unsigned>(coordIndex),
						static_cast<unsigned>(transformFlags));
			}
		}
		device->SetStreamSource(0, m_vb, sizeof(CasterVertex));
		device->SetIndices(m_ib, m_vbOffset);
		if (FixedFunctionCapture::Enabled())
			FixedFunctionCapture::Capture_Indexed_Draw(device, D3DPT_TRIANGLELIST, 0, vertexCount, m_ibOffset, indexCount / 3);
		result = device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, vertexCount, m_ibOffset, indexCount / 3);
		m_vbOffset += vertexCount;
		m_ibOffset += indexCount;
	}

	if (tracingShadows())
		shadowTrace.failures += FAILED(result);

	batch.vertices.clear();
	batch.indices.clear();
}

void RetailTerrainShadow::flushAllBatches(IDirect3DDevice8 *device)
{
	flushBatch(device, nullptr, m_opaque);
	for (std::size_t i = 0; i < m_activeCutouts; ++i)
		flushBatch(device, m_cutouts[i].texture, m_cutouts[i].geometry);
	releaseCutoutTextures();
}

void RetailTerrainShadow::projectMesh(const Vector3 *geometry, const Vector2 *uv, const Matrix3D &transform,
	Int vertices, bool skin, CasterVertex *dest) const
{
	for (Int i = 0; i < vertices; ++i)
	{
		Vector3 world = geometry[i];
		if (!skin)
			Matrix3D::Transform_Vector(transform, geometry[i], &world);
		Vector3 p;
		project(world, p);
		dest[i] = {p.X * m_size - 0.5f, p.Y * m_size - 0.5f, p.Z, 1.0f,
			p.Z, 0.0f, uv ? uv[i].X : 0.0f, uv ? uv[i].Y : 0.0f};
	}
}

ProjectionKey RetailTerrainShadow::projectionKey(MeshClass &mesh, const Matrix3D &transform,
	const Vector3 *geometry, const Vector2 *uv, bool skin) const
{
	ProjectionKey key;
	std::size_t at = 0;
	const auto add = [&](float value) { key.values[at++] = std::bit_cast<std::uint32_t>(value); };
	for (const Vector3 *axis : {&m_centre, &m_right, &m_up, &m_ray})
		for (int i = 0; i < 3; ++i)
			add((*axis)[i]);
	add(m_width);
	add(m_height);
	add(m_viewDistance);
	add(static_cast<float>(m_size));
	if (!skin)
		for (int row = 0; row < 3; ++row)
			for (int column = 0; column < 4; ++column)
				add(transform[row][column]);
	key.geometry = geometry;
	key.uv = uv;
	key.pose = skin ? mesh.Get_Pose_Revision() : 0;
	return key;
}

void RetailTerrainShadow::castMesh(MeshClass &mesh, const Matrix3D &transform, Bool tree)
{
	auto *model = mesh.Peek_Model();
	const auto vertices = model->Get_Vertex_Count();
	const auto triangles = model->Get_Polygon_Count();
	if (!vertices || !triangles || vertices > static_cast<Int>(MaxBatchVertices))
		return;
	const bool skin = model->Get_Flag(MeshGeometryClass::SKIN);
	if (skin && (!mesh.Get_Container() || !mesh.Get_Container()->Get_HTree()))
		return;
	const Vector3 *geometry = model->Get_Vertex_Array();
	if (skin)
	{
		const auto positions = mesh.Peek_Deformed_Positions();
		if (positions.size() < static_cast<std::size_t>(vertices))
			return;
		geometry = positions.data();
	}
	auto *texture = tree || mesh.Is_Alpha() ? model->Peek_Single_Texture() : nullptr;
	const Vector2 *uv = texture ? model->Get_UV_Array() : nullptr;
	auto *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DTexture8 *cutout = uv ? texture->Peek_D3D_Texture() : nullptr;
	if (uv && !cutout)
	{
		texture->Init();
		cutout = texture->Peek_D3D_Texture();
	}

	const auto recordTrace = [&](const CasterVertex *projected) {
		if (!tracingShadows())
			return;
		if (tree)
		{
			++shadowTrace.trees;
			shadowTrace.treeCutouts += cutout != nullptr;
			for (Int i = 0; i < vertices; ++i)
				for (float value : {projected[i].x, projected[i].y, projected[i].depth})
					shadowTrace.treeHash = (shadowTrace.treeHash ^ std::bit_cast<uint32_t>(value)) * 16777619u;
		}
		else
			++shadowTrace.props;
	};

	const auto indexCount = static_cast<std::size_t>(triangles) * 3;
	const TriIndex *polygons = model->Get_Polygon_Array();
	if (indexCount > MaxBatchIndices)
	{
		std::vector<CasterVertex> fallback(vertices);
		projectMesh(geometry, uv, transform, vertices, skin, fallback.data());
		if (m_layerCasters)
			m_layerCasters->Queue_Casters(std::as_bytes(std::span(fallback)),
				std::as_bytes(std::span(polygons, static_cast<std::size_t>(triangles))),
				sizeof(TriIndex) == 6 ? Render::IndexFormat::UInt16 : Render::IndexFormat::UInt32, cutout);
		device->SetTexture(1, cutout);
		device->SetPixelShader(cutout ? m_cutoutShader : m_depthShader);
		device->SetRenderState(D3DRS_ALPHATESTENABLE, cutout != nullptr);
		if (FixedFunctionCapture::Enabled())
			FixedFunctionCapture::Capture_Up_Draw(device, D3DPT_TRIANGLELIST, triangles, fallback.data(), sizeof(CasterVertex), vertices,
				polygons, sizeof(TriIndex) == 6 ? D3DFMT_INDEX16 : D3DFMT_INDEX32);
		const HRESULT result = device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, vertices, triangles,
			polygons, sizeof(TriIndex) == 6 ? D3DFMT_INDEX16 : D3DFMT_INDEX32,
			fallback.data(), sizeof(CasterVertex));
		if (SUCCEEDED(result))
			DX8Wrapper::User_Pointer_Drawn("terrain-shadow-caster",
				{{fallback.data(), static_cast<std::size_t>(vertices) * sizeof(CasterVertex)}},
				{{polygons, static_cast<std::size_t>(triangles) * sizeof(TriIndex)}});
		if (tracingShadows())
			shadowTrace.failures += FAILED(result);
		recordTrace(fallback.data());
		return;
	}

	CasterBatch &batch = cutout ? cutoutBatch(cutout) : m_opaque;
	if (batch.vertices.size() + static_cast<std::size_t>(vertices) > MaxBatchVertices ||
		batch.indices.size() + indexCount > MaxBatchIndices)
		flushBatch(device, cutout, batch);

	const std::size_t baseVertex = batch.vertices.size();
	batch.vertices.resize(baseVertex + static_cast<std::size_t>(vertices));
	const std::span<CasterVertex> projected(batch.vertices.data() + baseVertex, static_cast<std::size_t>(vertices));
	const auto project = [&] { projectMesh(geometry, uv, transform, vertices, skin, projected.data()); };
	auto &stats = RenderStats::instance();
	if (tree)
		project();
	else if (mesh.Projection_Cache().fill(projectionKey(mesh, transform, geometry, uv, skin), std::as_writable_bytes(projected), project))
		stats.shadowReused.fetch_add(projected.size(), std::memory_order_relaxed);
	if (!tree)
		stats.shadowCast.fetch_add(projected.size(), std::memory_order_relaxed);

	const std::size_t baseIndex = batch.indices.size();
	batch.indices.resize(baseIndex + indexCount);
	const auto offset = static_cast<std::uint16_t>(baseVertex);
	for (Int i = 0; i < triangles; ++i)
	{
		const auto &tri = polygons[i];
		const std::size_t dst = baseIndex + static_cast<std::size_t>(i) * 3;
		batch.indices[dst] = static_cast<std::uint16_t>(offset + tri.I);
		batch.indices[dst + 1] = static_cast<std::uint16_t>(offset + tri.J);
		batch.indices[dst + 2] = static_cast<std::uint16_t>(offset + tri.K);
	}

	recordTrace(batch.vertices.data() + baseVertex);
}

void RetailTerrainShadow::castObject(RenderObjClass &object)
{
	if (object.Is_Hidden() || object.Is_Animation_Hidden())
		return;
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto &mesh = static_cast<MeshClass &>(object);
		if (!mesh.Is_Translucent() || mesh.Is_Alpha())
			castMesh(mesh, mesh.Get_Transform());
		return;
	}
	for (Int i = 0; i < object.Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *child = object.Get_Sub_Object(i);
		if (!child)
			continue;
		castObject(*child);
		child->Release_Ref();
	}
}

static void collectCasterSkins(RenderObjClass &object, std::vector<MeshClass *> &skins)
{
	if (object.Is_Hidden() || object.Is_Animation_Hidden())
		return;
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto &mesh = static_cast<MeshClass &>(object);
		if (!mesh.Is_Translucent() || mesh.Is_Alpha())
		{
			(void)mesh.Get_Transform();
			skins.push_back(&mesh);
		}
		return;
	}
	for (Int i = 0; i < object.Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *child = object.Get_Sub_Object(i);
		if (!child)
			continue;
		collectCasterSkins(*child, skins);
		child->Release_Ref();
	}
}

static void prepareCasterTransforms(RenderObjClass &object)
{
	if (object.Is_Hidden() || object.Is_Animation_Hidden())
		return;
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto &mesh = static_cast<MeshClass &>(object);
		if (!mesh.Is_Translucent() || mesh.Is_Alpha())
			(void)mesh.Get_Transform();
		return;
	}
	for (Int i = 0; i < object.Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass *child = object.Get_Sub_Object(i);
		if (!child)
			continue;
		prepareCasterTransforms(*child);
		child->Release_Ref();
	}
}

void RetailTerrainShadow::prepareCasters(SceneClass &scene, const CameraClass *camera, const Vector3 &centre)
{
	const auto &settings = RetailINIStartup::shadowSettings();
	m_viewDistance = settings.maxViewDistance;
	m_width = m_height = m_viewDistance;
	const auto &sun = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay][0].lightPos;
	Vector3 ray(sun.x, sun.y, sun.z);
	const auto &weather = SnowManager::drawSnapshot();
	if (weather.hasLightningShadowRay)
		ray = weather.lightningShadowRay;
	if (ray.Z >= -0.01f)
		return;

	m_centre.Set(centre.X, centre.Y, std::max(centre.Z, settings.minTerrainHeight));
	m_ray = ray;
	m_ray.Normalize();
	Vector3::Cross_Product(Vector3(0, 0, 1), m_ray, &m_right);
	if (m_right.Length2() < 1e-6f)
		m_right.Set(1, 0, 0);
	m_right.Normalize();
	Vector3::Cross_Product(m_ray, m_right, &m_up);
	if (camera)
		fitToView(*camera, settings.minTerrainHeight);

	const auto *rtsScene = dynamic_cast<const RTS3DScene *>(&scene);
	if (!rtsScene)
		return;
	SceneIterator *it = scene.Create_Iterator();
	for (it->First(); !it->Is_Done(); it->Next())
	{
		auto *object = it->Current_Item();
		if (object->Class_ID() != RenderObjClass::CLASSID_HLOD && object->Class_ID() != RenderObjClass::CLASSID_MESH)
			continue;
		if (!rtsScene->castsRetailShadow(object))
			continue;
		const auto &sphere = object->Get_Bounding_Sphere();
		if (contains(sphere.Center, sphere.Radius))
			prepareCasterTransforms(*object);
	}
	scene.Destroy_Iterator(it);
}

void RetailTerrainShadow::render(SceneClass &scene, const CameraClass *camera, const Vector3 &centre, Int size,
	W3DLayerShadows *layerCasters)
{
	DrawListLabelScope drawListLabel("terrain-shadow-map");
	m_ready = false;
	const auto& settings = RetailINIStartup::shadowSettings();
	if (settings.mapSize)
		size = std::min(size, settings.mapSize);
	m_viewDistance = settings.maxViewDistance;
	m_width = m_height = m_viewDistance;
	const auto &sun = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay][0].lightPos;
	Vector3 ray(sun.x, sun.y, sun.z);
	const auto &weather = SnowManager::drawSnapshot();
	const Bool lightning = weather.hasLightningShadowRay;
	if (lightning)
		ray = weather.lightningShadowRay;
	if (ray.Z >= -0.01f || !prepare(std::clamp(size, 256, 4096)))
		return;

	m_centre.Set(centre.X, centre.Y, std::max(centre.Z, settings.minTerrainHeight));
	m_ray = ray;
	m_ray.Normalize();
	Vector3::Cross_Product(Vector3(0, 0, 1), m_ray, &m_right);
	if (m_right.Length2() < 1e-6f)
		m_right.Set(1, 0, 0);
	m_right.Normalize();
	Vector3::Cross_Product(m_ray, m_right, &m_up);
	const Int clipped = camera ? fitToView(*camera, settings.minTerrainHeight) : -1;

	auto *device = DX8Wrapper::_Get_D3D_Device8();
	IDirect3DSurface8 *target = nullptr;
	IDirect3DSurface8 *depth = nullptr;
	IDirect3DVertexBuffer8 *previousVb = nullptr;
	IDirect3DIndexBuffer8 *previousIb = nullptr;
	UINT previousStride = 0;
	UINT previousBaseVertex = 0;
	D3DVIEWPORT8 viewport;
	device->GetRenderTarget(&target);
	device->GetDepthStencilSurface(&depth);
	device->GetViewport(&viewport);
	device->GetStreamSource(0, &previousVb, &previousStride);
	device->GetIndices(&previousIb, &previousBaseVertex);
	DWORD coordIndex = 0, texTransform = 0, zBias = 0;
	if (tracingShadows())
	{
		const unsigned sequence = shadowTrace.sequence + 1;
		shadowTrace = {};
		shadowTrace.sequence = sequence;
		device->GetTextureStageState(1, D3DTSS_TEXCOORDINDEX, &coordIndex);
		device->GetTextureStageState(1, D3DTSS_TEXTURETRANSFORMFLAGS, &texTransform);
		device->GetRenderState(D3DRS_ZBIAS, &zBias);
	}
	const HRESULT targetResult = target && depth ? device->SetRenderTarget(m_surface, m_depth) : E_FAIL;
	HRESULT clearResult = E_FAIL;
	if (SUCCEEDED(targetResult))
	{
		const D3DVIEWPORT8 shadowViewport{0, 0, DWORD(m_size), DWORD(m_size), 0, 1};
		device->SetViewport(&shadowViewport);
		clearResult = device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xffff0000, 1.0f, 0);
		device->SetRenderState(D3DRS_ZENABLE, TRUE);
		device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
		device->SetRenderState(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
		device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
		device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
		device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
		device->SetRenderState(D3DRS_ALPHAREF, 96);
		device->SetRenderState(D3DRS_FOGENABLE, FALSE);
		device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
		device->SetRenderState(D3DRS_COLORWRITEENABLE, 15);
		device->SetVertexShader(CasterFvf);
		const float encode[4] = {1.0f, 255.0f / 256.0f, m_floatDepth ? 0.0f : -1.0f / 255.0f, 0.0f};
		device->SetPixelShaderConstant(0, encode, 1);
		setStage(1, D3DTADDRESS_WRAP, D3DTEXF_LINEAR);
		for (DWORD stage = 0; stage < 2; ++stage)
		{
			device->SetTextureStageState(stage, D3DTSS_TEXCOORDINDEX, stage);
			device->SetTextureStageState(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		}
		m_vbOffset = 0;
		m_ibOffset = 0;
		m_opaque.vertices.clear();
		m_opaque.indices.clear();
		releaseCutoutTextures();
		m_layerCasters = layerCasters;

		const auto *rtsScene = dynamic_cast<const RTS3DScene *>(&scene);
		m_casterObjects.clear();
		m_casterSkins.clear();
		SceneIterator *it = scene.Create_Iterator();
		for (it->First(); !it->Is_Done(); it->Next())
		{
			auto *object = it->Current_Item();
			if (object->Class_ID() != RenderObjClass::CLASSID_HLOD && object->Class_ID() != RenderObjClass::CLASSID_MESH)
				continue;
			if (!rtsScene || !rtsScene->castsRetailShadow(object))
				continue;
			const auto &sphere = object->Get_Bounding_Sphere();
			if (contains(sphere.Center, sphere.Radius))
			{
				m_casterObjects.push_back(object);
				collectCasterSkins(*object, m_casterSkins);
			}
		}
		scene.Destroy_Iterator(it);
		RetailFX::prepareSkinPoses(m_casterSkins, false);
		for (RenderObjClass *object : m_casterObjects)
			castObject(*object);
		if (TheTerrainRenderObject)
			TheTerrainRenderObject->castRetailTreeShadows(*this);
		flushAllBatches(device);
		m_layerCasters = nullptr;
		device->SetStreamSource(0, previousVb, previousStride);
		device->SetIndices(previousIb, previousBaseVertex);
		device->SetTexture(1, nullptr);
		device->SetPixelShader(0);
		device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
		device->SetRenderTarget(target, depth);
		device->SetViewport(&viewport);
		DX8Wrapper::Invalidate_Cached_Render_States();
		ShaderClass::Invalidate();
		m_ready = true;
		if (layerCasters)
		{
			void *effectTexture = m_floatDepth ? DX8Wrapper::Get_Effect_Texture9(m_texture) : nullptr;
			layerCasters->Finish_Casters(static_cast<unsigned>(m_size), m_floatDepth ? m_texture : nullptr, effectTexture);
			const auto path = W3DLayerShadows::Audit_Path(m_preparedFrame, "dxvk");
			if (effectTexture && !path.empty())
				RetailFX::dumpShadowSurfaceR32F(DX8Wrapper::Get_Effect_Device9(), effectTexture, path.c_str());
		}
	}
	if (tracingShadows())
		std::fprintf(stderr,
			"[Retail Shadow] pass=%u game=%u center=(%.3f,%.3f,%.3f) size=%d view=%.3f minTerrain=%.3f fit=%.1fx%.1f clipped=%d float=%d target=%08x clear=%08x props=%u trees=%u cutouts=%u hash=%08x failures=%u coord=%u texTransform=%u zBias=%u casterStage1Mismatches=%u\n",
			shadowTrace.sequence, m_preparedFrame, m_centre.X, m_centre.Y, m_centre.Z, m_size,
			m_viewDistance, settings.minTerrainHeight, m_width, m_height, clipped, m_floatDepth,
			static_cast<unsigned>(targetResult), static_cast<unsigned>(clearResult), shadowTrace.props, shadowTrace.trees,
			shadowTrace.treeCutouts, shadowTrace.treeHash, shadowTrace.failures, static_cast<unsigned>(coordIndex),
			static_cast<unsigned>(texTransform), static_cast<unsigned>(zBias), shadowTrace.casterStage1Mismatches);
	if (tracingShadows() && TheW3DShadowManager)
		std::fprintf(stderr, "[Retail Shadow] light game=%u lightning=%d ray=(%.3f,%.3f,%.3f) color=%08x\n",
			m_preparedFrame, lightning, m_ray.X, m_ray.Y, m_ray.Z, TheW3DShadowManager->getShadowColor());
	if (previousVb) previousVb->Release();
	if (previousIb) previousIb->Release();
	if (target) target->Release();
	if (depth) depth->Release();
}

void RetailTerrainShadow::traceReceiver(bool compiled, bool authored, bool legacy) const
{
	if (tracingShadows())
		std::fprintf(stderr, "[Retail Shadow] receiver=%u game=%u compiled=%d authored=%d legacy=%d ready=%d\n",
			shadowTrace.sequence, m_preparedFrame, compiled, authored, legacy, m_ready);
}

void RetailTerrainShadow::worldToShadowMatrix(D3DMATRIX &matrix) const
{
	const Vector3 right = m_right * (1.0f / m_width);
	const Vector3 up = m_up * (-1.0f / m_height);
	const Vector3 ray = m_ray * (1.0f / m_viewDistance);
	matrix = D3DXMATRIX(right.X, up.X, ray.X, 0,
		right.Y, up.Y, ray.Y, 0, right.Z, up.Z, ray.Z, 0,
		0.5f - Vector3::Dot_Product(m_centre, right),
		0.5f - Vector3::Dot_Product(m_centre, up),
		0.5f - Vector3::Dot_Product(m_centre, ray), 1);
}

bool RetailTerrainShadow::getAuthoredShadow(void *&texture, D3DMATRIX &worldToShadow, float &texelSize) const
{
	if (!m_ready || !m_floatDepth || ShaderClass::Is_Backface_Culling_Inverted())
		return false;
	texture = DX8Wrapper::Get_Effect_Texture9(m_texture);
	if (!texture)
		return false;
	worldToShadowMatrix(worldToShadow);
	texelSize = 1.0f / m_size;
	return true;
}

bool RetailTerrainShadow::getLayerReceiver(W3DTerrainShadowReceiver &receiver) const
{
	if (!m_ready || !m_floatDepth)
		return false;
	D3DMATRIX projection;
	worldToShadowMatrix(projection);
	std::memcpy(receiver.worldToShadow, &projection, sizeof(receiver.worldToShadow));
	const RGBColor light = terrainLightWithoutSun();
	receiver.texture = m_texture;
	receiver.fillRed = light.red;
	receiver.fillGreen = light.green;
	receiver.fillBlue = light.blue;
	receiver.viewDistance = m_viewDistance;
	receiver.mapSize = m_size;
	return true;
}

bool RetailTerrainShadow::beginTerrainPass()
{
	if (!m_ready || ShaderClass::Is_Backface_Culling_Inverted())
		return false;

	Matrix4x4 view;
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, view);
	D3DXMATRIX inverse;
	if (!D3DXMatrixInverse(&inverse, nullptr, reinterpret_cast<const D3DXMATRIX *>(&view)))
		return false;

	D3DXMATRIX projection;
	worldToShadowMatrix(projection);
	const float offset = 0.5f / m_size;
	auto *device = DX8Wrapper::_Get_D3D_Device8();
	DX8Wrapper::Apply_Render_State_Changes();
	for (Int pass = 0; pass < 4; ++pass)
	{
		projection._41 += (pass & 1) ? offset : -offset;
		projection._42 += (pass & 2) ? offset : -offset;
		const D3DXMATRIX transform = inverse * projection;
		device->SetTransform(static_cast<D3DTRANSFORMSTATETYPE>(D3DTS_TEXTURE0 + pass), &transform);
		device->SetTexture(pass, m_texture);
		DX8Wrapper::Set_DX8_Texture_Stage_State(pass, D3DTSS_TEXCOORDINDEX, D3DTSS_TCI_CAMERASPACEPOSITION);
		DX8Wrapper::Set_DX8_Texture_Stage_State(pass, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_COUNT3);
		setStage(pass, D3DTADDRESS_CLAMP, D3DTEXF_POINT);
		projection._41 -= (pass & 1) ? offset : -offset;
		projection._42 -= (pass & 2) ? offset : -offset;
	}

	const RGBColor light = terrainLightWithoutSun();
	const float constants[3][4] = {
		{1.0f / 255.0f, 1.5f / m_viewDistance, 1.0f, 0.0f},
		{light.red - 1.0f, light.green - 1.0f, light.blue - 1.0f, 1.0f},
		{float(m_size), 0.0f, 0.0f, 0.0f}
	};
	device->SetPixelShaderConstant(0, constants, 3);
	DX8Wrapper::Set_Pixel_Shader(m_receiveShader);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_EQUAL);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, TRUE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_SRCBLEND, D3DBLEND_DESTCOLOR);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_DESTBLEND, D3DBLEND_ZERO);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHATESTENABLE, FALSE);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_FOGENABLE, FALSE);
	return true;
}

void RetailTerrainShadow::endTerrainPass()
{
	DX8Wrapper::Set_Pixel_Shader(0);
	for (Int stage = 0; stage < 4; ++stage)
	{
		DX8Wrapper::_Get_D3D_Device8()->SetTexture(stage, nullptr);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXCOORDINDEX, stage);
		DX8Wrapper::Set_DX8_Texture_Stage_State(stage, D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
	}
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ZWRITEENABLE, TRUE);
	DX8Wrapper::Invalidate_Cached_Render_States();
	ShaderClass::Invalidate();
}
