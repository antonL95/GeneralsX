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

std::optional<ReflectedSceneView> Make_Reflected_Scene_View(const ReflectionCamera &camera,
	float waterLevel, const std::array<float, 4> &clipBounds, Render::FrontFace sceneFrontFace);

class RetailWaterReflectionScene
{
public:
	using DrawScene = std::function<bool(const ReflectedSceneView &, Render::PixelFormat depthFormat)>;

	explicit RetailWaterReflectionScene(Render::Device &device);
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
