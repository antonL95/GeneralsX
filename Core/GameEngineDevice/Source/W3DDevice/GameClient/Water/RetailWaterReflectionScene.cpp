#include "RetailWaterReflectionScene.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace RetailFX
{

std::optional<ReflectedSceneView> Make_Reflected_Scene_View(const ReflectionCamera &camera,
	float waterLevel, const std::array<float, 4> &clipBounds, Render::FrontFace sceneFrontFace)
{
	const auto finite = [](float value) { return std::isfinite(value); };
	if (!finite(waterLevel) || !finite(camera.nearDistance) || !finite(camera.farDistance) ||
		!(0.0f < camera.nearDistance && camera.nearDistance < camera.farDistance) ||
		!std::all_of(clipBounds.begin(), clipBounds.end(), finite) || !std::all_of(camera.viewPlane.begin(), camera.viewPlane.end(), finite) ||
		!(clipBounds[0] < clipBounds[2] && clipBounds[1] < clipBounds[3]) ||
		!(camera.viewPlane[0] < camera.viewPlane[2] && camera.viewPlane[1] < camera.viewPlane[3]))
		return std::nullopt;

	ReflectionTransform reflected = camera.cameraToWorld;
	for (const auto &row : reflected)
		if (!std::all_of(row.begin(), row.end(), finite))
			return std::nullopt;
	for (std::size_t column = 0; column < 3; ++column)
		reflected[2][column] = -reflected[2][column];
	reflected[2][3] = 2.0f * waterLevel - reflected[2][3];

	ReflectedSceneView result{};
	for (std::size_t row = 0; row < 3; ++row)
	{
		for (std::size_t column = 0; column < 3; ++column)
		{
			result.worldToCamera[row][column] = reflected[column][row];
			result.worldToCamera[row][3] -= reflected[column][row] * reflected[column][3];
		}
	}

	const auto crop = [&](std::size_t edge) {
		const auto axis = edge % 2;
		return std::lerp(camera.viewPlane[axis], camera.viewPlane[axis + 2], (clipBounds[edge] + 1.0f) * 0.5f);
	};
	const float left = crop(0);
	const float bottom = crop(1);
	const float right = crop(2);
	const float top = crop(3);
	if (!(left < right && bottom < top))
		return std::nullopt;
	const float depth = -camera.farDistance / (camera.farDistance - camera.nearDistance);
	auto &projection = result.projection;
	projection[0] = {2.0f / (right - left), 0.0f, (right + left) / (right - left), 0.0f};
	projection[1] = {0.0f, 2.0f / (top - bottom), (top + bottom) / (top - bottom), 0.0f};
	projection[2] = {0.0f, 0.0f, depth, camera.nearDistance * depth};
	projection[3] = {0.0f, 0.0f, -1.0f, 0.0f};

	const std::array<float, 4> plane{reflected[2][0], reflected[2][1], reflected[2][2], reflected[2][3] - waterLevel};
	const std::array<float, 4> oppositeCorner{
		((plane[0] > 0.0f ? 1.0f : -1.0f) + projection[0][2]) / projection[0][0],
		((plane[1] > 0.0f ? 1.0f : -1.0f) + projection[1][2]) / projection[1][1],
		-1.0f, (1.0f + projection[2][2]) / projection[2][3]};
	const float denominator = std::inner_product(plane.begin(), plane.end(), oppositeCorner.begin(), 0.0f);
	if (!(denominator > 0.0f) || !finite(denominator))
		return std::nullopt;
	for (std::size_t column = 0; column < 4; ++column)
		projection[2][column] = plane[column] / denominator;

	result.frontFace = sceneFrontFace == Render::FrontFace::Clockwise
		? Render::FrontFace::CounterClockwise : Render::FrontFace::Clockwise;
	return result;
}

RetailWaterReflectionScene::RetailWaterReflectionScene(Render::Device &device, Render::PixelFormat depthFormat) : m_device(device)
{
	m_colorDesc.format = Render::PixelFormat::BGRA8;
	m_colorDesc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled | Render::TextureUsage::CopySource;
	m_colorDesc.label = "reflected water scene color";
	m_depthDesc.format = depthFormat;
	m_depthDesc.usage = Render::TextureUsage::DepthTarget;
	m_depthDesc.label = "reflected water scene depth";
}

RetailWaterReflectionScene::~RetailWaterReflectionScene()
{
	if (m_color)
		m_device.Release_Texture(m_color);
	if (m_depth)
		m_device.Release_Texture(m_depth);
}

bool RetailWaterReflectionScene::Set_Target_Size(std::uint32_t width, std::uint32_t height)
{
	if (m_color && width == m_colorDesc.width && height == m_colorDesc.height)
		return true;
	Render::TextureDesc colorDesc = m_colorDesc;
	Render::TextureDesc depthDesc = m_depthDesc;
	colorDesc.width = depthDesc.width = width;
	colorDesc.height = depthDesc.height = height;
	const Render::TextureId color = m_device.Create_Texture(colorDesc);
	if (!color)
		return false;
	const Render::TextureId depth = m_device.Create_Texture(depthDesc);
	if (!depth)
	{
		m_device.Release_Texture(color);
		return false;
	}
	if (m_color)
		m_device.Release_Texture(m_color);
	if (m_depth)
		m_device.Release_Texture(m_depth);
	m_color = color;
	m_depth = depth;
	m_colorDesc = colorDesc;
	m_depthDesc = depthDesc;
	return true;
}

Render::TextureId RetailWaterReflectionScene::Draw(const ReflectionCamera &camera, float waterLevel,
	const std::array<float, 4> &clipBounds, Render::FrontFace sceneFrontFace, std::uint32_t width, std::uint32_t height,
	const DrawScene &drawScene)
{
	const auto view = Make_Reflected_Scene_View(camera, waterLevel, clipBounds, sceneFrontFace);
	if (!view || !drawScene || width == 0 || height == 0 || !Set_Target_Size(width, height))
		return {};

	Render::PassDesc pass;
	pass.label = "reflected water scene";
	pass.colorCount = 1;
	pass.color[0].texture = m_color;
	pass.color[0].load = Render::LoadAction::Clear;
	for (float &channel : pass.color[0].clearColor)
		channel = 1.0f;
	pass.depth.texture = m_depth;
	pass.depth.depthLoad = Render::LoadAction::Clear;
	pass.depth.depthStore = Render::StoreAction::DontCare;
	pass.depth.stencilLoad = m_depthDesc.format == Render::PixelFormat::Depth32Float
		? Render::LoadAction::DontCare : Render::LoadAction::Clear;
	pass.depth.stencilStore = Render::StoreAction::DontCare;
	m_device.Begin_Pass(pass);
	m_device.Set_Viewport({0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), 0.0f, 1.0f});
	const bool drawn = drawScene(*view, m_depthDesc.format);
	m_device.End_Pass();
	return drawn ? m_color : Render::TextureId{};
}

}
