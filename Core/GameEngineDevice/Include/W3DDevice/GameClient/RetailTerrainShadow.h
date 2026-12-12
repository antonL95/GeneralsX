#pragma once

#include "WW3D2/dx8wrapper.h"
#include "WW3D2/projectioncache.h"

#include <cstddef>
#include <cstdint>
#include <vector>

class CameraClass;
class MeshClass;
class RenderObjClass;
class SceneClass;
class W3DLayerShadows;

struct W3DTerrainShadowReceiver
{
	const void *texture = nullptr;
	float worldToShadow[4][4] = {};
	float fillRed = 0.0f;
	float fillGreen = 0.0f;
	float fillBlue = 0.0f;
	float viewDistance = 0.0f;
	int mapSize = 0;
};

class RetailTerrainShadow : public DX8_CleanupHook
{
public:
	RetailTerrainShadow();
	~RetailTerrainShadow();
	void ReleaseResources() override;
	void ReAcquireResources() override;

	void prepareCasters(SceneClass &scene, const CameraClass *camera, const Vector3 &centre);
	void render(SceneClass &scene, const CameraClass *camera, const Vector3 &centre, Int size,
		W3DLayerShadows *layerCasters = nullptr);
	void castMesh(MeshClass &mesh, const Matrix3D &transform, Bool tree = FALSE);
	bool contains(const Vector3 &position, Real radius) const;
	bool beginTerrainPass();
	void endTerrainPass();
	bool isReady() const { return m_ready; }
	bool getAuthoredShadow(void *&texture, D3DMATRIX &worldToShadow, float &texelSize) const;
	bool getLayerReceiver(W3DTerrainShadowReceiver &receiver) const;
	void setPreparedFrame(UnsignedInt frame) { m_preparedFrame = frame; }
	void traceReceiver(bool compiled, bool authored, bool legacy) const;

private:
	struct CasterVertex
	{
		float x, y, depth, rhw;
		float depthU, depthV;
		float u, v;
	};

	struct CasterBatch
	{
		std::vector<CasterVertex> vertices;
		std::vector<std::uint16_t> indices;
	};

	struct CutoutBatch
	{
		IDirect3DTexture8 *texture = nullptr;
		CasterBatch geometry;
	};

	bool prepare(Int size);
	void castObject(RenderObjClass &object);
	ProjectionKey projectionKey(MeshClass &mesh, const Matrix3D &transform,
		const Vector3 *geometry, const Vector2 *uv, bool skin) const;
	void projectMesh(const Vector3 *geometry, const Vector2 *uv, const Matrix3D &transform,
		Int vertices, bool skin, CasterVertex *dest) const;
	CasterBatch &cutoutBatch(IDirect3DTexture8 *texture);
	void flushBatch(IDirect3DDevice8 *device, IDirect3DTexture8 *cutout, CasterBatch &batch);
	void flushAllBatches(IDirect3DDevice8 *device);
	void releaseCutoutTextures();
	Int fitToView(const CameraClass &camera, Real floor);
	void traceFit(const Vector3 *corners) const;
	void project(const Vector3 &position, Vector3 &coord) const;
	void worldToShadowMatrix(D3DMATRIX &matrix) const;

	IDirect3DTexture8 *m_texture = nullptr;
	IDirect3DSurface8 *m_surface = nullptr;
	IDirect3DSurface8 *m_depth = nullptr;
	IDirect3DVertexBuffer8 *m_vb = nullptr;
	IDirect3DIndexBuffer8 *m_ib = nullptr;
	DWORD m_depthShader = 0;
	DWORD m_cutoutShader = 0;
	DWORD m_receiveShader = 0;
	Int m_size = 0;
	unsigned m_vbOffset = 0;
	unsigned m_ibOffset = 0;
	Real m_viewDistance = 1500.0f;
	Real m_width = 1500.0f;
	UnsignedInt m_preparedFrame = 0;
	Real m_height = 1500.0f;
	bool m_ready = false;
	bool m_floatDepth = false;
	Vector3 m_centre;
	Vector3 m_right;
	Vector3 m_up;
	Vector3 m_ray;
	CasterBatch m_opaque;
	std::vector<CutoutBatch> m_cutouts;
	std::vector<RenderObjClass *> m_casterObjects;
	std::vector<MeshClass *> m_casterSkins;
	std::size_t m_activeCutouts = 0;
	W3DLayerShadows *m_layerCasters = nullptr;
};

extern RetailTerrainShadow *TheRetailTerrainShadow;
