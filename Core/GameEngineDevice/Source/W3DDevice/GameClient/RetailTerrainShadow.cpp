#include "W3DDevice/GameClient/RetailTerrainShadow.h"

#include "Common/GlobalData.h"
#include "Common/RetailINIStartup.h"
#include "GameClient/Snow.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DLayerShadows.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/scene.h"
#include "WW3D2/renderstats.h"
#include "WWMath/matrix3d.h"
#include "d3dx8math.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

RetailTerrainShadow *TheRetailTerrainShadow = nullptr;

namespace
{
constexpr auto ShadowDepthFloat = static_cast<D3DFORMAT>(114);
struct ShadowTrace
{
	unsigned sequence = 0;
	unsigned props = 0;
	unsigned trees = 0;
	unsigned treeCutouts = 0;
};

ShadowTrace shadowTrace;

bool tracingShadows()
{
	static const bool enabled = std::getenv("GENERALSX_TRACE_RETAIL_SHADOWS") != nullptr;
	return enabled;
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
	m_size = 0;
	if (m_texture)
	{
		m_texture->Release();
		m_texture = nullptr;
	}
}

void RetailTerrainShadow::ReAcquireResources()
{
	m_ready = false;
}

bool RetailTerrainShadow::prepare(Int size)
{
	if (m_size == size && m_texture)
		return true;
	ReleaseResources();
	auto *device = DX8Wrapper::_Get_D3D_Device8();
	if (!device || FAILED(device->CreateTexture(size, size, 1, D3DUSAGE_RENDERTARGET, ShadowDepthFloat, D3DPOOL_DEFAULT, &m_texture)))
		return false;
	DX8Wrapper::Texture_Created(m_texture);
	DX8Wrapper::Texture_Named(m_texture, "terrain-shadow");
	m_size = size;
	return true;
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

static bool hasAlphaTest(const MeshModelClass &model)
{
	if (model.Has_Shader_Array(0))
	{
		for (Int i = 0; i < model.Get_Polygon_Count(); ++i)
			if (model.Get_Shader(i, 0).Get_Alpha_Test() == ShaderClass::ALPHATEST_ENABLE)
				return true;
		return false;
	}
	return model.Get_Single_Shader(0).Get_Alpha_Test() == ShaderClass::ALPHATEST_ENABLE;
}

static bool castsMeshShadow(MeshClass &mesh)
{
	if (!mesh.Is_Translucent() || mesh.Is_Alpha())
		return true;
	const auto *model = mesh.Peek_Model();
	return model && hasAlphaTest(*model);
}

void RetailTerrainShadow::castMesh(MeshClass &mesh, const Matrix3D &transform, Bool tree)
{
	auto *model = mesh.Peek_Model();
	if (!model || model->Get_Vertex_Count() <= 0 || model->Get_Polygon_Count() <= 0)
		return;
	const auto *container = mesh.Get_Container();
	const auto *skeleton = model->Get_Flag(MeshGeometryClass::SKIN) && container ? container->Get_HTree() : nullptr;
	const bool cutoutMesh = tree || mesh.Is_Alpha() || mesh.Is_Translucent();
	auto *texture = cutoutMesh && model->Get_UV_Array() ? model->Peek_Single_Texture() : nullptr;
	auto *cutout = texture ? texture->Peek_D3D_Texture() : nullptr;
	if (texture && !cutout)
	{
		texture->Init();
		cutout = texture->Peek_D3D_Texture();
	}
	m_layerCasters->Queue_Caster(*model, skeleton, transform, cutout);
	if (tracingShadows())
	{
		if (tree)
		{
			++shadowTrace.trees;
			shadowTrace.treeCutouts += cutout != nullptr;
		}
		else
			++shadowTrace.props;
	}
}

void RetailTerrainShadow::castObject(RenderObjClass &object)
{
	if (object.Is_Hidden() || object.Is_Animation_Hidden())
		return;
	if (object.Class_ID() == RenderObjClass::CLASSID_DYNAMESH)
	{
		m_layerCasters->Refuse_Dynamic_Caster();
		return;
	}
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto &mesh = static_cast<MeshClass &>(object);
		if (castsMeshShadow(mesh))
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


static void prepareCasterTransforms(RenderObjClass &object)
{
	if (object.Is_Hidden() || object.Is_Animation_Hidden())
		return;
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto &mesh = static_cast<MeshClass &>(object);
		if (castsMeshShadow(mesh))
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
	m_ready = false;
	if (!layerCasters)
		return;
	const auto start = std::chrono::steady_clock::now();
	const auto &settings = RetailINIStartup::shadowSettings();
	if (settings.mapSize)
		size = std::min(size, settings.mapSize);
	m_viewDistance = settings.maxViewDistance;
	m_width = m_height = m_viewDistance;
	const auto &sun = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay][0].lightPos;
	Vector3 ray(sun.x, sun.y, sun.z);
	const auto &weather = SnowManager::drawSnapshot();
	if (weather.hasLightningShadowRay)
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
	if (tracingShadows())
		shadowTrace = {shadowTrace.sequence + 1};

	m_layerCasters = layerCasters;
	if (const auto *rtsScene = dynamic_cast<const RTS3DScene *>(&scene))
	{
		SceneIterator *it = scene.Create_Iterator();
		for (it->First(); !it->Is_Done(); it->Next())
		{
			auto *object = it->Current_Item();
			const int kind = object->Class_ID();
			if (kind != RenderObjClass::CLASSID_HLOD && kind != RenderObjClass::CLASSID_MESH && kind != RenderObjClass::CLASSID_DYNAMESH)
				continue;
			if (!rtsScene->castsRetailShadow(object))
				continue;
			const auto &sphere = object->Get_Bounding_Sphere();
			if (contains(sphere.Center, sphere.Radius))
				castObject(*object);
		}
		scene.Destroy_Iterator(it);
	}
	if (TheTerrainRenderObject)
		TheTerrainRenderObject->castRetailTreeShadows(*this);
	m_layerCasters = nullptr;

	D3DMATRIX matrix;
	worldToShadowMatrix(matrix);
	RetailShadowLayer::ShadowProjection projection;
	for (int axis = 0; axis < 3; ++axis)
		for (int coefficient = 0; coefficient < 4; ++coefficient)
			projection.rows[axis][coefficient] = matrix.m[coefficient][axis];
	projection.texel[0] = 1.0f / m_size;
	layerCasters->Finish_Casters(m_size, projection, m_texture, DX8Wrapper::Get_Effect_Texture9(m_texture));
	m_ready = true;
	RenderStats::add(RenderStats::instance().shadowNanoseconds,
		std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count());
	if (tracingShadows())
		std::fprintf(stderr,
			"[Retail Shadow] pass=%u game=%u center=(%.3f,%.3f,%.3f) size=%d view=%.3f minTerrain=%.3f fit=%.1fx%.1f clipped=%d props=%u trees=%u cutouts=%u\n",
			shadowTrace.sequence, m_preparedFrame, m_centre.X, m_centre.Y, m_centre.Z, m_size,
			m_viewDistance, settings.minTerrainHeight, m_width, m_height, clipped, shadowTrace.props,
			shadowTrace.trees, shadowTrace.treeCutouts);
}

void RetailTerrainShadow::traceReceiver(bool compiled, bool authored) const
{
	if (tracingShadows())
		std::fprintf(stderr, "[Retail Shadow] receiver=%u game=%u compiled=%d authored=%d ready=%d\n",
			shadowTrace.sequence, m_preparedFrame, compiled, authored, m_ready);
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
	if (!m_ready || ShaderClass::Is_Backface_Culling_Inverted())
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
	if (!m_ready)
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
