#pragma once

#include "W3DDevice/GameClient/W3DLayerPost.h"
#include "WW3D2/FrameMath.h"
#include "WW3D2/RenderDevice.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>

namespace RetailFX
{
class SmudgeBackdropPass;
struct SmudgeLayerVertex;
using SmudgeLayerFan = std::array<SmudgeLayerVertex, 5>;
}

class RenderObjClass;
class W3DLayerBuffers;
class W3DLayerMeshDraw;
class W3DLayerRenderCache;
class W3DLayerShadows;
class W3DLayerTerrainScene;
class W3DLayerTextures;

class W3DLayerInterfacePass
{
public:
	virtual ~W3DLayerInterfacePass() = default;
	virtual bool Prepare(Render::Device &, W3DLayerTextures &) = 0;
	virtual void Draw(Render::Device &, const Render::TargetFormats &, int width, int height) = 0;
};

struct W3DLayerPicture
{
	const std::uint8_t *pixels = nullptr;
	int width = 0;
	int height = 0;
};

namespace Render { class LayerParticles; class LayerParticleMotion; }

struct W3DLayerScene
{
	Render::TextureId color;
	Render::TextureId depth;
	Render::TextureId resolved;
	Render::TargetFormats formats;
	int width = 0;
	int height = 0;
	unsigned frame = 0;
};

class W3DLayerFrame
{
public:
	static std::unique_ptr<W3DLayerFrame> Create(Render::Backend backend, void *nativeWindow, std::string *error);
	~W3DLayerFrame();

	void Set_Gamma(float gamma, float bright, float contrast);
	void Set_Samples(std::uint32_t samples);
	void Set_Scene_Clear_Alpha(float alpha) { SceneClearAlpha = alpha; }
	std::uint32_t Samples() const { return Scene.formats.samples; }
	void Set_Post(const W3DLayerPostSettings &settings, int glowSize);
	Render::TextureId Ensure_Lookup_Volume(std::uint64_t revision, const std::uint8_t *pixels, std::uint32_t size)
	{
		return Post ? Post->Ensure_Lookup_Volume(revision, pixels, size) : Render::TextureId{};
	}
	void Set_Interface_Pass(std::unique_ptr<W3DLayerInterfacePass> pass);
	void Set_Old_Scene(const W3DLayerPicture *picture) { OldScene = picture; }
	W3DLayerPostCounts Post_Counts() const { return Post->Counts(); }
	void Draw(int gameWidth, int gameHeight, int targetWidth, int targetHeight, bool windowed, const std::string *picturePath,
		bool present = true, const W3DLayerPicture *oldFrame = nullptr);
	void Resize_Backbuffer(int targetWidth, int targetHeight);
	void Begin();
	bool Prepare_Reflection_World(unsigned frame);
	bool Draw_Reflection_World(const Render::TargetFormats &formats, int width, int height, unsigned frame,
		const std::function<void()> &drawWorld);
	static bool Is_Drawing_Reflection_World() { return ReflectionWorldOpen; }
	static W3DLayerFrame *Active_World() { return ActiveWorldFrame; }
	bool Draw_Smudge_Fans(std::span<const RetailFX::SmudgeLayerFan> fans);
	using Pre_Scene_Pass = std::function<void(const W3DLayerScene &)>;
	bool Begin_Mesh_Scene(int width, int height, unsigned frame, const Pre_Scene_Pass &preScene = {});
	void End_Mesh_Scene(unsigned frame);
	const W3DLayerScene *Active_Scene() const { return ScenePassOpen ? &Scene : nullptr; }
	void Abandon();
	bool Frame_Open() const { return FrameOpen; }
	bool Uses_Native_World() const { return NativeWorld; }
	std::uint64_t Frames_Opened() const { return Opened; }
	std::uint64_t Frames_Ended() const { return Ended; }
	Render::Device &Device() { return *Layer; }
	W3DLayerTextures &Textures() { return *Mirrors; }
	W3DLayerBuffers &Buffers() { return *BufferTwins; }
	W3DLayerTerrainScene *Terrain() { return TerrainScene.get(); }
	const W3DLayerRenderCache *Render_Cache() const { return Cache.get(); }
	W3DLayerShadows *Shadows() { return ShadowCasters.get(); }
	Render::LayerParticles *Particles() { return ParticlePass.get(); }
	Render::LayerParticleMotion *Particle_Motion() { return ParticleMotion.get(); }
	void Prewarm_Effects();
	void Prewarm_Render_Object(RenderObjClass &object);
	void Prewarm_Scene_Additions(std::span<RenderObjClass *const> objects);

private:
	W3DLayerFrame(std::unique_ptr<Render::Device> device, bool liveDefaultMesh, bool nativeWorld);
	bool Ensure_Scene(int width, int height);
	void Begin_Scene_Pass();
	void Resume_Scene_Pass();
	Render::TextureId Draw_Interface(Render::TextureId postOutput, int width, int height);
	void Upload_Picture(const W3DLayerPicture &picture, Render::TextureId &texture, int &width, int &height, const char *label);
	Render::ReadbackId Read_Shown(Render::TextureId texture, int width, int height);
	std::vector<std::uint8_t> Take_Picture(Render::ReadbackId picture, int width, int height);
	void Write_Picture(Render::ReadbackId picture, const std::string &path, int width, int height);
	void End();

	std::unique_ptr<Render::Device> Layer;
	const bool NativeWorld;
	std::unique_ptr<W3DLayerTextures> Mirrors;
	std::unique_ptr<W3DLayerBuffers> BufferTwins;
	std::unique_ptr<W3DLayerRenderCache> Cache;
	std::unique_ptr<W3DLayerShadows> ShadowCasters;
	std::unique_ptr<Render::LayerParticles> ParticlePass;
	std::unique_ptr<Render::LayerParticleMotion> ParticleMotion;
	std::unique_ptr<W3DLayerMeshDraw> MeshDraw;
	std::unique_ptr<W3DLayerTerrainScene> TerrainScene;
	std::unique_ptr<W3DLayerPost> Post;
	std::unique_ptr<RetailFX::SmudgeBackdropPass> SmudgePass;
	std::unique_ptr<W3DLayerInterfacePass> InterfacePass;
	W3DLayerPostSettings PostSettings;
	int GlowSize = 0;
	const W3DLayerPicture *OldScene = nullptr;
	Render::TextureId OldSceneTexture;
	int OldSceneWidth = 0;
	int OldSceneHeight = 0;
	W3DLayerScene Scene;
	float SceneClearAlpha = 0.0f;
	std::uint32_t WantedSamples = 1;
	std::uint32_t PrewarmedSamples = 0;
	Render::TextureId OldFrame;
	int OldFrameWidth = 0;
	int OldFrameHeight = 0;
	Render::TextureId InterfaceColor;
	int InterfaceWidth = 0;
	int InterfaceHeight = 0;
	int TargetWidth = 0;
	int TargetHeight = 0;
	bool HasRamp = false;
	bool FrameOpen = false;
	bool ScenePassOpen = false;
	inline static thread_local bool ReflectionWorldOpen = false;
	inline static thread_local W3DLayerFrame *ActiveWorldFrame = nullptr;
	bool MeshSceneDrawn = false;
	std::uint64_t Opened = 0;
	std::uint64_t Ended = 0;
	std::uint16_t Ramp[3 * Render::GammaRampEntries] = {};
};
