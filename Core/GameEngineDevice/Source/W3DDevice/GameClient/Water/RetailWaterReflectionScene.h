#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <functional>
#include <optional>

namespace RetailFX
{

using ReflectionTransform = std::array<std::array<float, 4>, 3>;
using ReflectionProjection = std::array<std::array<float, 4>, 4>;

struct ReflectionCamera
{
	ReflectionTransform cameraToWorld;
	std::array<float, 4> viewPlane;
	float nearDistance;
	float farDistance;
};

struct ReflectedSceneView
{
	ReflectionTransform worldToCamera;
	ReflectionProjection projection;
	Render::FrontFace frontFace;
};

class WaterReflectionFrame
{
public:
	void Begin() { m_texture = {}; }
	void Set(float plane, Render::TextureId texture) { m_plane = plane; m_texture = texture; }
	Render::TextureId For_Plane(float plane) const { return plane == m_plane ? m_texture : Render::TextureId{}; }
	Render::TextureId Current() const { return m_texture; }

private:
	float m_plane = 0.0f;
	Render::TextureId m_texture;
};

std::optional<ReflectedSceneView> Make_Reflected_Scene_View(const ReflectionCamera &camera,
	float waterLevel, const std::array<float, 4> &clipBounds, Render::FrontFace sceneFrontFace);

constexpr bool Standing_Water_Uses_Pca(bool usePca, bool hasLayerReflection, bool reflectionSourceValid,
	bool retailReflectionEnabled, bool waterReflectionsEnabled)
{
	return usePca && hasLayerReflection && reflectionSourceValid &&
		retailReflectionEnabled && waterReflectionsEnabled;
}

constexpr bool Mirror_Can_Be_Reused(bool cameraMoved, bool reusedLastTime, bool textureValid, bool levelChanged)
{
	return !cameraMoved && !reusedLastTime && textureValid && !levelChanged;
}

class RetailWaterReflectionScene
{
public:
	using DrawScene = std::function<bool(const ReflectedSceneView &, Render::PixelFormat depthFormat)>;

	explicit RetailWaterReflectionScene(Render::Device &device, Render::PixelFormat depthFormat = Render::PixelFormat::Depth32Float);
	~RetailWaterReflectionScene();
	RetailWaterReflectionScene(const RetailWaterReflectionScene &) = delete;
	RetailWaterReflectionScene &operator=(const RetailWaterReflectionScene &) = delete;

	Render::TextureId Draw(const ReflectionCamera &camera, float waterLevel, const std::array<float, 4> &clipBounds,
		Render::FrontFace sceneFrontFace, std::uint32_t width, std::uint32_t height, const DrawScene &drawScene);

private:
	bool Set_Target_Size(std::uint32_t width, std::uint32_t height);

	Render::Device &m_device;
	Render::TextureDesc m_colorDesc;
	Render::TextureDesc m_depthDesc;
	Render::TextureId m_color;
	Render::TextureId m_depth;
};

}
