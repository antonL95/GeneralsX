#pragma once

#include "WW3D2/dx8wrapper.h"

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
		W3DLayerShadows *layerCasters);
	void castMesh(MeshClass &mesh, const Matrix3D &transform, Bool tree = FALSE);
	bool contains(const Vector3 &position, Real radius) const;
	bool isReady() const { return m_ready; }
	bool getAuthoredShadow(void *&texture, D3DMATRIX &worldToShadow, float &texelSize) const;
	bool getLayerReceiver(W3DTerrainShadowReceiver &receiver) const;
	void setPreparedFrame(UnsignedInt frame) { m_preparedFrame = frame; }
	void traceReceiver(bool compiled, bool authored) const;

private:
	bool prepare(Int size);
	void castObject(RenderObjClass &object);
	Int fitToView(const CameraClass &camera, Real floor);
	void traceFit(const Vector3 *corners) const;
	void project(const Vector3 &position, Vector3 &coord) const;
	void worldToShadowMatrix(D3DMATRIX &matrix) const;

	IDirect3DTexture8 *m_texture = nullptr;
	Int m_size = 0;
	Real m_viewDistance = 1500.0f;
	Real m_width = 1500.0f;
	UnsignedInt m_preparedFrame = 0;
	Real m_height = 1500.0f;
	bool m_ready = false;
	Vector3 m_centre;
	Vector3 m_right;
	Vector3 m_up;
	Vector3 m_ray;
	W3DLayerShadows *m_layerCasters = nullptr;
};

extern RetailTerrainShadow *TheRetailTerrainShadow;
