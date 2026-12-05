#pragma once

#include "WW3D2/RenderDevice.h"
#include "W3DDevice/GameClient/LayerCursorImage.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace RetailFX
{

class LayerCursorMailbox
{
public:
	~LayerCursorMailbox();

	void Publish(LayerCursorState state);
	std::unique_ptr<const LayerCursorState> Take_Latest();

private:
	static_assert(std::atomic<const LayerCursorState *>::is_always_lock_free);
	std::atomic<const LayerCursorState *> m_pending{nullptr};
};

class LayerCursorPass
{
public:
	explicit LayerCursorPass(Render::Device &device, Render::PixelFormat targetFormat);
	~LayerCursorPass();
	LayerCursorPass(const LayerCursorPass &) = delete;
	LayerCursorPass &operator=(const LayerCursorPass &) = delete;

	bool Prepare_Before_Overlay(LayerCursorMailbox &mailbox, std::string &error);
	bool Prepare_Geometry(std::uint32_t drawableWidth, std::uint32_t drawableHeight, std::string &error);
	void Draw_Prepared(std::uint32_t drawableWidth, std::uint32_t drawableHeight);
	bool Draw_In_Overlay(std::uint32_t drawableWidth, std::uint32_t drawableHeight, std::string &error);

private:
	bool Create_Pipeline(std::string &error);

	Render::Device &m_device;
	const std::thread::id m_renderThread;
	const Render::PixelFormat m_targetFormat;
	std::unique_ptr<const LayerCursorState> m_snapshot;
	std::weak_ptr<const LayerCursorImage> m_uploaded;
	Render::TextureId m_texture;
	Render::ShaderId m_vertex;
	Render::ShaderId m_pixel;
	Render::SamplerId m_sampler;
	Render::PipelineId m_pipeline;
	Render::UniformBinding m_bounds;
};

}
