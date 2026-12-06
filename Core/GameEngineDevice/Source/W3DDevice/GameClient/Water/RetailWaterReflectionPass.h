#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace RetailFX
{

Render::ColorAttachment Make_Scene_Color_Attachment(Render::TextureId color, Render::TextureId resolved, float clearAlpha);

struct ReflectionOverlayDraw
{
	Render::TextureId reflection;
	std::span<const std::array<float, 3>> positions;
	std::span<const std::uint16_t> indices;
	std::array<float, 16> view{};
	std::array<float, 16> projection{};
	std::array<float, 16> viewToTexture{};
	std::array<float, 4> strength{};
	Render::TargetFormats formats;
	Render::Viewport viewport;
	Render::ScissorRect scissor;
};

class RetailWaterReflectionOverlay
{
public:
	explicit RetailWaterReflectionOverlay(Render::Device &device);
	~RetailWaterReflectionOverlay();
	RetailWaterReflectionOverlay(const RetailWaterReflectionOverlay &) = delete;
	RetailWaterReflectionOverlay &operator=(const RetailWaterReflectionOverlay &) = delete;

	bool Draw(const ReflectionOverlayDraw &draw, std::string &error);

private:
	bool Ensure_Pipeline(const Render::TargetFormats &formats, std::string &error);

	Render::Device &m_device;
	Render::ShaderId m_vertex;
	Render::ShaderId m_pixel;
	Render::SamplerId m_sampler;
	Render::PipelineId m_pipeline;
	Render::TargetFormats m_formats;
};

class RetailWaterReflectionPass
{
public:
	explicit RetailWaterReflectionPass(Render::Device &device);
	~RetailWaterReflectionPass();
	RetailWaterReflectionPass(const RetailWaterReflectionPass &) = delete;
	RetailWaterReflectionPass &operator=(const RetailWaterReflectionPass &) = delete;

	Render::TextureId Draw(Render::TextureId source, std::uint32_t width, std::uint32_t height,
		const std::array<float, 4> &clipBounds, std::string &error);

private:
	bool Create_Pipeline(std::string &error);
	bool Set_Target_Size(std::uint32_t width, std::uint32_t height);

	Render::Device &m_device;
	Render::TextureDesc m_targetDesc;
	std::array<float, 4> m_clipBounds{};
	Render::TextureId m_target;
	Render::ShaderId m_vertex;
	Render::ShaderId m_pixel;
	Render::SamplerId m_sampler;
	Render::PipelineId m_pipeline;
};

}
