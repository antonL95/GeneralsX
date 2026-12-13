#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "Water/RetailWaterReflectionPass.h"

#include "SmudgeBackdropPass.h"
#include "W3DDevice/GameClient/LayerParticles.h"
#include "W3DDevice/GameClient/LayerParticleMotion.h"
#include "W3DDevice/GameClient/W3DLayerBuffers.h"
#include "W3DDevice/GameClient/W3DLayerMeshDraw.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"
#include "W3DDevice/GameClient/W3DLayerShadows.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/renderstats.h"
#include "W3DDevice/GameClient/W3DLayerTerrainScene.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DPictureDump.h"
#include "W3DDevice/GameClient/W3DScreenshot.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string_view>
#include <thread>
#include <unordered_set>
#include <vector>

std::unique_ptr<W3DLayerFrame> W3DLayerFrame::Create(Render::Backend backend, void *nativeWindow, std::string *error)
{
	auto device = Render::Create_Device(backend, nativeWindow, error);
	if (!device)
		return nullptr;
	const bool shaderLayer = (backend == Render::Backend::Metal || backend == Render::Backend::Vulkan) &&
		device->Caps().shaderPipelines;
	return std::unique_ptr<W3DLayerFrame>(new W3DLayerFrame(std::move(device), shaderLayer, shaderLayer));
}

W3DLayerFrame::W3DLayerFrame(std::unique_ptr<Render::Device> device, bool liveDefaultMesh, bool nativeWorld)
	: Layer(std::move(device)), NativeWorld(nativeWorld), Mirrors(std::make_unique<W3DLayerTextures>(*Layer)),
	  BufferTwins(std::make_unique<W3DLayerBuffers>(*Layer, *Mirrors)), Post(std::make_unique<W3DLayerPost>(*Layer))
{
	if (Layer->Caps().shaderPipelines)
	{
		Post->Set_Lookup_Effect_Loader([] { return RetailFX::loadEffectFile("shaders/compiled/postfx_lookuptable.fxo"); });
		Cache = std::make_unique<W3DLayerRenderCache>(*Layer);
		ShadowCasters = std::make_unique<W3DLayerShadows>(*Layer, *Mirrors, *Cache);
		ParticlePass = std::make_unique<Render::LayerParticles>(*Layer);
		ParticleMotion = std::make_unique<Render::LayerParticleMotion>(*Layer);
		MeshDraw = std::make_unique<W3DLayerMeshDraw>(*Layer, *BufferTwins, *Mirrors, *Cache,
			ShadowCasters->Palette_Cache(), liveDefaultMesh, NativeWorld);
		TerrainScene = std::make_unique<W3DLayerTerrainScene>(*Layer, *BufferTwins, *Mirrors, *Cache);
	}
}

W3DLayerFrame::~W3DLayerFrame()
{
	InterfacePass.reset();
	if (InterfaceColor)
		Layer->Release_Texture(InterfaceColor);
	TerrainScene.reset();
	ParticlePass.reset();
	ParticleMotion.reset();
	MeshDraw.reset();
	ShadowCasters.reset();
	Cache.reset();
	if (Scene.color)
		Layer->Release_Texture(Scene.color);
	if (Scene.depth)
		Layer->Release_Texture(Scene.depth);
	if (Scene.resolved)
		Layer->Release_Texture(Scene.resolved);
	if (OldFrame)
		Layer->Release_Texture(OldFrame);
	if (OldSceneTexture)
		Layer->Release_Texture(OldSceneTexture);
	Post.reset();
	SmudgePass.reset();
	BufferTwins.reset();
	Mirrors.reset();
	Layer.reset();
}

void W3DLayerFrame::Prewarm_Effects()
{
	if (MeshDraw)
		MeshDraw->Ensure_Sorted_Program_Loaded();
	if (Post)
		Post->Ensure_Lookup_Effect_Loaded();
	if (ShadowCasters)
		ShadowCasters->Prewarm();
	if (PrewarmedSamples != WantedSamples)
	{
		Render::TargetFormats formats;
		formats.color[0] = Render::PixelFormat::BGRA8;
		formats.colorCount = 1;
		formats.depth = Layer->Caps().depth24Stencil8 ?
			Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
		formats.samples = WantedSamples;
		if (ParticlePass)
			ParticlePass->Prewarm(formats);
		if (TerrainScene)
			TerrainScene->Prewarm_Decals(formats);
		PrewarmedSamples = WantedSamples;
	}
}

namespace
{
void collectPrewarmMeshes(RenderObjClass &object, std::unordered_set<MeshModelClass *> &seen,
	std::vector<MeshClass *> &meshes, const W3DLayerBuffers *skipPrepared)
{
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto &mesh = static_cast<MeshClass &>(object);
		if (auto *model = mesh.Peek_Model())
		{
			if ((!skipPrepared || !skipPrepared->Has_Prepared_Mesh(*model)) && seen.insert(model).second)
			{
				mesh.Add_Ref();
				meshes.push_back(&mesh);
			}
		}
	}
	for (int index = 0; index < object.Get_Num_Sub_Objects(); ++index)
	{
		if (auto *child = object.Get_Sub_Object(index))
		{
			collectPrewarmMeshes(*child, seen, meshes, skipPrepared);
			child->Release_Ref();
		}
	}
}
}

void W3DLayerFrame::Prewarm_Render_Object(RenderObjClass &object)
{
	std::unordered_set<MeshModelClass *> seen;
	std::vector<MeshClass *> meshes;
	collectPrewarmMeshes(object, seen, meshes, nullptr);
	const bool registerModels = BufferTwins->Has_Map_Mesh_Bindings();
	for (auto *mesh : meshes)
	{
		if (auto *model = mesh->Peek_Model())
		{
			BufferTwins->Prewarm_Mesh(*model);
			if (ShadowCasters)
				ShadowCasters->Prewarm_Mesh(*model);
			if (MeshDraw)
				MeshDraw->Prewarm_Fixed_Mesh(*model);
			RetailFX::prewarmRetailMesh(*mesh, MeshDraw.get(), registerModels);
		}
		mesh->Release_Ref();
	}
}

void W3DLayerFrame::Prewarm_Scene_Additions(std::span<RenderObjClass *const> objects)
{
	if (objects.empty())
		return;
	std::unordered_set<MeshModelClass *> seen;
	std::vector<MeshClass *> meshes;
	for (auto *object : objects)
		if (object)
			collectPrewarmMeshes(*object, seen, meshes, BufferTwins.get());
	if (meshes.empty())
		return;
	const bool registerModels = BufferTwins->Has_Map_Mesh_Bindings();
	for (auto *mesh : meshes)
	{
		if (auto *model = mesh->Peek_Model())
		{
			BufferTwins->Prewarm_Mesh(*model);
			if (ShadowCasters)
				ShadowCasters->Prewarm_Mesh(*model);
			if (MeshDraw)
				MeshDraw->Prewarm_Fixed_Mesh(*model);
			RetailFX::prewarmRetailMesh(*mesh, MeshDraw.get(), registerModels);
		}
		mesh->Release_Ref();
	}
	Layer->Flush_Uploads();
}

void W3DLayerFrame::Set_Gamma(float gamma, float bright, float contrast)
{
	Render::Gamma_Ramp(gamma, bright, contrast, false, Ramp);
	HasRamp = true;
}

void W3DLayerFrame::Set_Samples(std::uint32_t samples)
{
	const std::uint32_t mask = Layer->Caps().sampleCountMask;
	std::uint32_t chosen = 1;
	for (std::uint32_t count = 2; count <= 8 && count <= samples; count *= 2)
		if (mask & count)
			chosen = count;
	WantedSamples = chosen;
}

void W3DLayerFrame::Set_Post(const W3DLayerPostSettings &settings, int glowSize)
{
	PostSettings = settings;
	GlowSize = glowSize;
}

void W3DLayerFrame::Set_Interface_Pass(std::unique_ptr<W3DLayerInterfacePass> pass)
{
	InterfacePass = std::move(pass);
	if (!InterfacePass && InterfaceColor)
	{
		Layer->Release_Texture(InterfaceColor);
		InterfaceColor = {};
	}
}

bool W3DLayerFrame::Ensure_Scene(int width, int height)
{
	if (width == Scene.width && height == Scene.height && WantedSamples == Scene.formats.samples &&
		Scene.color && Scene.depth && (WantedSamples == 1 || Scene.resolved))
		return true;
	if (Scene.color)
		Layer->Release_Texture(Scene.color);
	if (Scene.depth)
		Layer->Release_Texture(Scene.depth);
	if (Scene.resolved)
		Layer->Release_Texture(Scene.resolved);
	Scene.resolved = {};
	Scene.formats.color[0] = Render::PixelFormat::BGRA8;
	Scene.formats.colorCount = 1;
	Scene.formats.depth = Layer->Caps().depth24Stencil8 ?
		Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
	Scene.formats.samples = WantedSamples;
	Render::TextureDesc color;
	color.format = Scene.formats.color[0];
	color.width = static_cast<std::uint32_t>(width);
	color.height = static_cast<std::uint32_t>(height);
	color.usage = Render::TextureUsage::Sampled | Render::TextureUsage::ColorTarget | Render::TextureUsage::CopySource;
	color.label = "scene colour";
	if (Scene.formats.samples > 1)
	{
		Scene.resolved = Layer->Create_Texture(color);
		color.samples = Scene.formats.samples;
		color.usage = Render::TextureUsage::ColorTarget;
		color.label = "scene colour samples";
	}
	Scene.color = Layer->Create_Texture(color);
	Render::TextureDesc depth = color;
	depth.format = Scene.formats.depth;
	depth.usage = Render::TextureUsage::DepthTarget;
	depth.label = "scene depth";
	Scene.depth = Layer->Create_Texture(depth);
	Scene.width = width;
	Scene.height = height;
	return Scene.color && Scene.depth && (WantedSamples == 1 || Scene.resolved);
}

void W3DLayerFrame::Upload_Picture(const W3DLayerPicture &picture, Render::TextureId &texture, int &width, int &height,
	const char *label)
{
	if (picture.width != width || picture.height != height)
	{
		if (texture)
			Layer->Release_Texture(texture);
		Render::TextureDesc desc;
		desc.format = Render::PixelFormat::BGRA8;
		desc.width = static_cast<std::uint32_t>(picture.width);
		desc.height = static_cast<std::uint32_t>(picture.height);
		desc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::CopySource | Render::TextureUsage::CopyDestination;
		desc.label = label;
		texture = Layer->Create_Texture(desc);
		width = picture.width;
		height = picture.height;
	}
	Render::TextureRegion region;
	region.width = static_cast<std::uint32_t>(picture.width);
	region.height = static_cast<std::uint32_t>(picture.height);
	Layer->Upload_Texture(texture, region, picture.pixels, static_cast<std::uint32_t>(picture.width) * 4,
		static_cast<std::uint32_t>(picture.width * picture.height) * 4);
}

Render::ReadbackId W3DLayerFrame::Read_Shown(Render::TextureId texture, int width, int height)
{
	Render::TextureRegion region;
	region.width = static_cast<std::uint32_t>(width);
	region.height = static_cast<std::uint32_t>(height);
	return Layer->Read_Texture(texture, region);
}

std::vector<std::uint8_t> W3DLayerFrame::Take_Picture(Render::ReadbackId picture, int width, int height)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!Layer->Readback_Ready(picture) && std::chrono::steady_clock::now() < end)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
	if (!Layer->Take_Readback(picture, pixels.data(), static_cast<std::uint32_t>(width) * 4))
		pixels.clear();
	return pixels;
}

void W3DLayerFrame::Write_Picture(Render::ReadbackId picture, const std::string &path, int width, int height)
{
	const std::vector<std::uint8_t> pixels = Take_Picture(picture, width, height);
	if (!pixels.empty())
		PictureDump::Write_BGRA(path, width, height, pixels.data(), width * 4);
}

void W3DLayerFrame::Begin()
{
	if (FrameOpen)
		return;
	Layer->Begin_Frame();
	if (ShadowCasters)
		ShadowCasters->Begin_Frame();
	BufferTwins->Set_In_Frame(true);
	FrameOpen = true;
	++Opened;
}

void W3DLayerFrame::End()
{
	BufferTwins->Set_In_Frame(false);
	Layer->End_Frame();
	RenderStats::instance().gpuMilliseconds.store(Layer->Last_Frame_Stats().gpuMilliseconds, std::memory_order_relaxed);
	if (ShadowCasters)
		ShadowCasters->Finish_Readback();
	if (MeshDraw)
		MeshDraw->Check_Readbacks();
	FrameOpen = false;
	MeshSceneDrawn = false;
	++Ended;
}

void W3DLayerFrame::Abandon()
{
	if (!FrameOpen)
		return;
	if (ScenePassOpen)
		End_Mesh_Scene(Scene.frame);
	Mirrors->Flush();
	End();
}

bool W3DLayerFrame::Prepare_Reflection_World(unsigned frame)
{
	if (!MeshDraw || !TerrainScene || !FrameOpen || ScenePassOpen || ReflectionWorldOpen || MeshSceneDrawn)
		return false;
	Layer->Set_Draw_Audit_Frame(frame);
	Mirrors->Flush();
	Layer->Flush_Uploads();
	return true;
}

bool W3DLayerFrame::Draw_Reflection_World(const Render::TargetFormats &formats, int width, int height,
	unsigned frame, const std::function<void()> &drawWorld)
{
	if (!MeshDraw || !TerrainScene || !FrameOpen || ScenePassOpen || ReflectionWorldOpen || MeshSceneDrawn ||
		width <= 0 || height <= 0 || !drawWorld)
		return false;
	ReflectionWorldOpen = true;
	MeshDraw->Begin(formats, frame, true);
	TerrainScene->Begin(formats, width, height, frame);
	drawWorld();
	MeshDraw->Flush_Mesh_Runs();
	TerrainScene->End(frame, true);
	MeshDraw->End(frame);
	ReflectionWorldOpen = false;
	return true;
}

bool W3DLayerFrame::Begin_Mesh_Scene(int width, int height, unsigned frame, const Pre_Scene_Pass &preScene)
{
	if (!MeshDraw || !FrameOpen || ScenePassOpen || ReflectionWorldOpen || width <= 0 || height <= 0 || !Ensure_Scene(width, height))
		return false;
	Scene.frame = frame;
	Layer->Set_Draw_Audit_Frame(frame);
	Mirrors->Flush();
	ShadowCasters->Draw_Casters(frame);
	if (preScene)
		preScene(Scene);
	Begin_Scene_Pass();
	ScenePassOpen = true;
	ActiveWorldFrame = this;
	MeshDraw->Begin(Scene.formats, frame);
	TerrainScene->Begin(Scene.formats, width, height, frame);
	return true;
}

void W3DLayerFrame::End_Mesh_Scene(unsigned frame)
{
	if (!ScenePassOpen)
		return;
	ActiveWorldFrame = nullptr;
	MeshDraw->Flush_Mesh_Runs();
	Layer->End_Pass();
	ScenePassOpen = false;
	MeshDraw->End(frame);
	TerrainScene->End(frame);
	MeshSceneDrawn = true;
}

bool W3DLayerFrame::Draw_Smudge_Fans(std::span<const RetailFX::SmudgeLayerFan> fans)
{
	if (!ScenePassOpen || ReflectionWorldOpen || fans.empty() || Scene.formats.samples != 1)
		return false;
	if (!SmudgePass)
		SmudgePass = std::make_unique<RetailFX::SmudgeBackdropPass>(*Layer);
	MeshDraw->Flush_Mesh_Runs();
	Layer->End_Pass();
	Render::TextureDesc sceneDesc;
	sceneDesc.format = Scene.formats.color[0];
	sceneDesc.width = static_cast<std::uint32_t>(Scene.width);
	sceneDesc.height = static_cast<std::uint32_t>(Scene.height);
	sceneDesc.usage = Render::TextureUsage::Sampled | Render::TextureUsage::ColorTarget | Render::TextureUsage::CopySource;
	std::string error;
	const bool drawn = SmudgePass->Draw_After_Scene(Scene.color, sceneDesc, Scene.depth, Scene.formats.depth, fans, error);
	Resume_Scene_Pass();
	return drawn;
}

void W3DLayerFrame::Begin_Scene_Pass()
{
	Render::PassDesc scene;
	scene.colorCount = 1;
	scene.color[0] = RetailFX::Make_Scene_Color_Attachment(Scene.color, Scene.resolved, SceneClearAlpha);
	scene.depth.texture = Scene.depth;
	scene.depth.depthLoad = Render::LoadAction::Clear;
	scene.depth.stencilLoad = Render::LoadAction::Clear;
	scene.depth.depthStore = Render::StoreAction::Store;
	scene.depth.stencilStore = Render::StoreAction::Store;
	scene.label = "scene";
	Layer->Begin_Pass(scene);
}

void W3DLayerFrame::Resume_Scene_Pass()
{
	Render::PassDesc scene;
	scene.colorCount = 1;
	scene.color[0].texture = Scene.color;
	scene.color[0].load = Render::LoadAction::Load;
	if (Scene.resolved)
	{
		scene.color[0].store = Render::StoreAction::DontCare;
		scene.color[0].resolveTarget = Scene.resolved;
	}
	scene.depth.texture = Scene.depth;
	scene.depth.depthLoad = Render::LoadAction::Load;
	scene.depth.stencilLoad = Render::LoadAction::Load;
	scene.depth.depthStore = Render::StoreAction::Store;
	scene.depth.stencilStore = Render::StoreAction::Store;
	scene.label = "scene";
	Layer->Begin_Pass(scene);
}

Render::TextureId W3DLayerFrame::Draw_Interface(Render::TextureId postOutput, int width, int height)
{
	if (!postOutput || !InterfacePass || !InterfacePass->Prepare(*Layer, *Mirrors))
		return {};
	Mirrors->Flush();
	Layer->Flush_Uploads();

	Render::TextureId output = postOutput;
	const bool sceneTarget = postOutput.value == Scene.resolved.value ||
		(Scene.formats.samples == 1 && postOutput.value == Scene.color.value);
	if (!sceneTarget && !Post->Can_Draw_Into(postOutput, width, height))
	{
		if (!InterfaceColor || width != InterfaceWidth || height != InterfaceHeight)
		{
			if (InterfaceColor)
				Layer->Release_Texture(InterfaceColor);
			Render::TextureDesc desc;
			desc.format = Render::PixelFormat::BGRA8;
			desc.width = static_cast<std::uint32_t>(width);
			desc.height = static_cast<std::uint32_t>(height);
			desc.usage = Render::TextureUsage::ColorTarget | Render::TextureUsage::Sampled |
				Render::TextureUsage::CopySource | Render::TextureUsage::CopyDestination;
			desc.label = "interface composite";
			InterfaceColor = Layer->Create_Texture(desc);
			InterfaceWidth = width;
			InterfaceHeight = height;
		}
		if (!InterfaceColor)
			return {};
		Render::TextureRegion region;
		region.width = static_cast<std::uint32_t>(width);
		region.height = static_cast<std::uint32_t>(height);
		Layer->Copy_Texture(postOutput, region, InterfaceColor, region);
		output = InterfaceColor;
	}

	Render::TargetFormats formats;
	formats.color[0] = Render::PixelFormat::BGRA8;
	formats.colorCount = 1;
	Render::PassDesc pass;
	pass.colorCount = 1;
	pass.color[0].texture = output;
	pass.color[0].load = Render::LoadAction::Load;
	pass.label = "interface";
	Layer->Begin_Pass(pass);
	InterfacePass->Draw(*Layer, formats, width, height);
	Layer->End_Pass();
	return output;
}

void W3DLayerFrame::Resize_Backbuffer(int targetWidth, int targetHeight)
{
	if (targetWidth <= 0 || targetHeight <= 0)
		return;
	if (targetWidth != TargetWidth || targetHeight != TargetHeight)
	{
		Layer->Resize_Backbuffer(static_cast<std::uint32_t>(targetWidth), static_cast<std::uint32_t>(targetHeight));
		TargetWidth = targetWidth;
		TargetHeight = targetHeight;
	}
}

void W3DLayerFrame::Draw(int gameWidth, int gameHeight, int targetWidth, int targetHeight, bool windowed,
	const std::string *picturePath, bool present, const W3DLayerPicture *oldFrame)
{
	if (gameWidth <= 0 || gameHeight <= 0 || targetWidth <= 0 || targetHeight <= 0)
	{
		Abandon();
		Mirrors->Flush();
		return;
	}
	if (!Ensure_Scene(gameWidth, gameHeight))
	{
		Abandon();
		return;
	}
	Post->Resize(gameWidth, gameHeight, GlowSize);
	Resize_Backbuffer(targetWidth, targetHeight);

	Begin();
	Mirrors->Flush();
	if (oldFrame != nullptr && oldFrame->pixels != nullptr && oldFrame->width > 0 && oldFrame->height > 0)
		Upload_Picture(*oldFrame, OldFrame, OldFrameWidth, OldFrameHeight, "old frame");
	else
		oldFrame = nullptr;
	if (!MeshSceneDrawn)
	{
		Begin_Scene_Pass();
		Layer->End_Pass();
	}

	const bool fromOldScene = !Uses_Native_World() && OldScene != nullptr && OldScene->pixels != nullptr &&
		OldScene->width > 0 && OldScene->height > 0;
	if (fromOldScene)
		Upload_Picture(*OldScene, OldSceneTexture, OldSceneWidth, OldSceneHeight, "old scene");
	const Render::TextureId nativeScene = Scene.resolved ? Scene.resolved : Scene.color;
	const Render::TextureId postInput = fromOldScene ? OldSceneTexture : nativeScene;
	const Render::TextureId postOutput = Post->Apply(postInput, PostSettings);
	const int postWidth = fromOldScene ? OldSceneWidth : gameWidth;
	const int postHeight = fromOldScene ? OldSceneHeight : gameHeight;

	const auto interfaceOutput = Draw_Interface(postOutput, postWidth, postHeight);
	const bool showOld = !Uses_Native_World() && !interfaceOutput && oldFrame != nullptr && OldFrame;
	const Render::TextureId shown = interfaceOutput ? interfaceOutput : showOld ? OldFrame : postOutput;
	const int shownWidth = showOld ? OldFrameWidth : postWidth;
	const int shownHeight = showOld ? OldFrameHeight : postHeight;

	Render::ReadbackId picture;
	Render::ReadbackId postPicture;
	Render::ReadbackId meshPicture;
	const std::vector<W3DScreenshotRequest> screenshots = W3D_TakeScreenshotRequests();
	if (picturePath || !screenshots.empty())
		picture = Read_Shown(shown, shownWidth, shownHeight);
	if (picturePath)
	{
		if (fromOldScene)
			postPicture = Read_Shown(postOutput, postWidth, postHeight);
		if (MeshSceneDrawn && MeshDraw->Wants_Picture())
			meshPicture = Read_Shown(nativeScene, gameWidth, gameHeight);
	}

	const Render::FitRect fit = Render::Fit_Rect(shownWidth, shownHeight, targetWidth, targetHeight);
	Render::PresentDesc presentDesc;
	presentDesc.source = shown;
	presentDesc.destination = {fit.x, fit.y, static_cast<std::uint32_t>(fit.width), static_cast<std::uint32_t>(fit.height)};
	presentDesc.gammaRamp = !windowed && HasRamp ? Ramp : nullptr;
	if (present)
		Layer->Present_Texture(presentDesc);
	End();

	if (picture)
	{
		const std::vector<std::uint8_t> pixels = Take_Picture(picture, shownWidth, shownHeight);
		if (pixels.empty())
			std::fprintf(stderr, "PICTURE frame readback failed\n");
		else
		{
			if (picturePath)
				PictureDump::Write_BGRA(*picturePath, shownWidth, shownHeight, pixels.data(), shownWidth * 4);
			if (!screenshots.empty())
				W3D_WriteScreenshots(screenshots, pixels.data(), static_cast<unsigned int>(shownWidth),
					static_cast<unsigned int>(shownHeight), static_cast<unsigned int>(shownWidth) * 4);
		}
	}
	if (postPicture)
	{
		std::string postPath = *picturePath;
		postPath.insert(postPath.size() - 4, "-post");
		Write_Picture(postPicture, postPath, postWidth, postHeight);
	}
	if (meshPicture)
	{
		std::string meshPath = *picturePath;
		meshPath.insert(meshPath.size() - 4, "-mesh");
		Write_Picture(meshPicture, meshPath, gameWidth, gameHeight);
	}
}
