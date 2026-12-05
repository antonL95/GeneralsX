#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <span>
#include <string>

namespace RetailFX
{

struct SmudgeLayerVertex
{
	std::array<float, 4> clipPosition;
	std::array<float, 2> backdropUV;
	float opacity;
};

using SmudgeLayerFan = std::array<SmudgeLayerVertex, 5>;

class SmudgeBackdropPass
{
public:
	explicit SmudgeBackdropPass(Render::Device &device);
	~SmudgeBackdropPass();
	SmudgeBackdropPass(const SmudgeBackdropPass &) = delete;
	SmudgeBackdropPass &operator=(const SmudgeBackdropPass &) = delete;

	bool Draw_After_Scene(Render::TextureId sceneColor, const Render::TextureDesc &sceneDesc,
		Render::TextureId sceneDepth, Render::PixelFormat depthFormat, std::span<const SmudgeLayerFan> fans,
		std::string &error);
	Render::TextureId Backdrop() const { return m_backdrop; }

private:
	bool Create_Pipeline(Render::PixelFormat color, Render::PixelFormat depth, std::string &error);
	bool Prepare_Backdrop(const Render::TextureDesc &sceneDesc, std::string &error);

	Render::Device &m_device;
	Render::TextureDesc m_backdropDesc;
	Render::TextureId m_backdrop;
	Render::PixelFormat m_colorFormat = Render::PixelFormat::Undefined;
	Render::PixelFormat m_depthFormat = Render::PixelFormat::Undefined;
	Render::ShaderId m_vertex;
	Render::ShaderId m_pixel;
	Render::SamplerId m_sampler;
	Render::PipelineId m_pipeline;
};

}
