#pragma once

#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "WW3D2/render2d.h"

#include <memory>

struct W3DVideoFrameData;
class Mouse;

class W3DLayerInterface final : public W3DLayerInterfacePass, public Render2DObserver
{
public:
	W3DLayerInterface();
	~W3DLayerInterface() override;

	void Begin_Scene_Overlay(Render::Device &device, W3DLayerTextures &mirrors, const Render::TargetFormats &targets, unsigned frame);
	void End_Scene_Overlay();
	void Begin_Capture(unsigned frame);
	void Record_Batch(const Render2DBatchView &batch) override;
	void Record_Glyph_Page(TextureClass &texture, SurfaceClass &source) override;
	void Record_Video_Source(TextureClass *texture, const std::shared_ptr<const W3DVideoFrameData> &frame);
	void Reset_Cursor_Capture();
	void Capture_Cursor(Mouse &mouse);
	bool Cursor_Drawn() const;
	bool Prepare(Render::Device &device, W3DLayerTextures &mirrors) override;
	void Draw(Render::Device &device, const Render::TargetFormats &targets, int width, int height) override;

private:
	struct State;
	std::unique_ptr<State> Data;
};
