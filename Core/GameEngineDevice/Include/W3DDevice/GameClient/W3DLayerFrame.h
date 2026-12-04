#pragma once

#include "WW3D2/FrameMath.h"
#include "WW3D2/RenderDevice.h"

#include <cstdint>
#include <memory>
#include <string>

class W3DLayerFrame
{
public:
	static std::unique_ptr<W3DLayerFrame> Create(Render::Backend backend, void *nativeWindow, std::string *error);

	void Set_Gamma(float gamma, float bright, float contrast);
	void Draw(int gameWidth, int gameHeight, int targetWidth, int targetHeight, bool windowed, const std::string *picturePath);
	Render::Device &Device() { return *Layer; }

private:
	explicit W3DLayerFrame(std::unique_ptr<Render::Device> device);
	void Resize_Scene(int width, int height);

	std::unique_ptr<Render::Device> Layer;
	Render::TextureId SceneColor;
	Render::TextureId SceneDepth;
	int SceneWidth = 0;
	int SceneHeight = 0;
	int TargetWidth = 0;
	int TargetHeight = 0;
	bool HasRamp = false;
	std::uint16_t Ramp[3 * Render::GammaRampEntries] = {};
};
