#pragma once

#include "WW3D2/FrameMath.h"
#include "WW3D2/RenderDevice.h"

#include <cstdint>
#include <memory>
#include <string>

class W3DLayerBuffers;
class W3DLayerTextures;

struct W3DLayerPicture
{
	const std::uint8_t *pixels = nullptr;
	int width = 0;
	int height = 0;
};

class W3DLayerFrame
{
public:
	static std::unique_ptr<W3DLayerFrame> Create(Render::Backend backend, void *nativeWindow, std::string *error);
	~W3DLayerFrame();

	void Set_Gamma(float gamma, float bright, float contrast);
	void Set_Samples(std::uint32_t samples);
	std::uint32_t Samples() const { return SceneSamples; }
	void Draw(int gameWidth, int gameHeight, int targetWidth, int targetHeight, bool windowed, const std::string *picturePath,
		bool present = true, const W3DLayerPicture *oldFrame = nullptr);
	void Begin();
	void Abandon();
	bool Frame_Open() const { return FrameOpen; }
	std::uint64_t Frames_Opened() const { return Opened; }
	std::uint64_t Frames_Ended() const { return Ended; }
	Render::Device &Device() { return *Layer; }
	W3DLayerTextures &Textures() { return *Mirrors; }
	W3DLayerBuffers &Buffers() { return *BufferTwins; }

private:
	explicit W3DLayerFrame(std::unique_ptr<Render::Device> device);
	void Resize_Scene(int width, int height);
	void Upload_Old_Frame(const W3DLayerPicture &picture);
	void End();

	std::unique_ptr<Render::Device> Layer;
	std::unique_ptr<W3DLayerTextures> Mirrors;
	std::unique_ptr<W3DLayerBuffers> BufferTwins;
	Render::TextureId SceneColor;
	Render::TextureId SceneDepth;
	Render::TextureId SceneResolved;
	std::uint32_t WantedSamples = 1;
	std::uint32_t SceneSamples = 1;
	int SceneWidth = 0;
	int SceneHeight = 0;
	Render::TextureId OldFrame;
	int OldFrameWidth = 0;
	int OldFrameHeight = 0;
	int TargetWidth = 0;
	int TargetHeight = 0;
	bool HasRamp = false;
	bool FrameOpen = false;
	std::uint64_t Opened = 0;
	std::uint64_t Ended = 0;
	std::uint16_t Ramp[3 * Render::GammaRampEntries] = {};
};
