#pragma once

#include "WW3D2/RenderDevice.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace RetailFX
{

struct LayerCursorImage
{
	LayerCursorImage(std::uint32_t width, std::uint32_t height, std::vector<std::uint8_t> bgra);

	const std::uint32_t width;
	const std::uint32_t height;
	const std::vector<std::uint8_t> bgra;
};

struct LayerCursorState
{
	std::int32_t x = 0;
	std::int32_t y = 0;
	std::int32_t hotspotX = 0;
	std::int32_t hotspotY = 0;
	bool visible = false;
	std::shared_ptr<const LayerCursorImage> image;
};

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
};

}
