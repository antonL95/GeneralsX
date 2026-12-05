#pragma once

#include "WW3D2/RenderDevice.h"

#include <array>
#include <cstdint>
#include <string>

namespace RetailFX
{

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
