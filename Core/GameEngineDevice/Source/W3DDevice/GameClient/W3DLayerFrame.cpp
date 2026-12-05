#include "W3DDevice/GameClient/W3DLayerFrame.h"

#include "W3DDevice/GameClient/W3DLayerBuffers.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DPictureDump.h"

#include <chrono>
#include <thread>
#include <vector>

std::unique_ptr<W3DLayerFrame> W3DLayerFrame::Create(Render::Backend backend, void *nativeWindow, std::string *error)
{
	auto device = Render::Create_Device(backend, nativeWindow, error);
	if (!device)
		return nullptr;
	return std::unique_ptr<W3DLayerFrame>(new W3DLayerFrame(std::move(device)));
}

W3DLayerFrame::W3DLayerFrame(std::unique_ptr<Render::Device> device)
	: Layer(std::move(device)), Mirrors(std::make_unique<W3DLayerTextures>(*Layer)),
	  BufferTwins(std::make_unique<W3DLayerBuffers>(*Layer, *Mirrors)), Post(std::make_unique<W3DLayerPost>(*Layer))
{
}

W3DLayerFrame::~W3DLayerFrame()
{
	if (SceneResolved)
		Layer->Release_Texture(SceneResolved);
	if (OldFrame)
		Layer->Release_Texture(OldFrame);
	if (OldSceneTexture)
		Layer->Release_Texture(OldSceneTexture);
	Post.reset();
	BufferTwins.reset();
	Mirrors.reset();
	Layer.reset();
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

void W3DLayerFrame::Resize_Scene(int width, int height)
{
	if (SceneColor)
		Layer->Release_Texture(SceneColor);
	if (SceneDepth)
		Layer->Release_Texture(SceneDepth);
	if (SceneResolved)
		Layer->Release_Texture(SceneResolved);
	SceneResolved = {};
	SceneSamples = WantedSamples;
	Render::TextureDesc color;
	color.format = Render::PixelFormat::BGRA8;
	color.width = static_cast<std::uint32_t>(width);
	color.height = static_cast<std::uint32_t>(height);
	color.usage = Render::TextureUsage::Sampled | Render::TextureUsage::ColorTarget | Render::TextureUsage::CopySource;
	color.label = "scene colour";
	if (SceneSamples > 1)
	{
		SceneResolved = Layer->Create_Texture(color);
		color.samples = SceneSamples;
		color.usage = Render::TextureUsage::ColorTarget;
		color.label = "scene colour samples";
	}
	SceneColor = Layer->Create_Texture(color);
	Render::TextureDesc depth = color;
	depth.format = Layer->Caps().depth24Stencil8 ? Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8;
	depth.usage = Render::TextureUsage::DepthTarget;
	depth.label = "scene depth";
	SceneDepth = Layer->Create_Texture(depth);
	SceneWidth = width;
	SceneHeight = height;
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

void W3DLayerFrame::Write_Picture(Render::ReadbackId picture, const std::string &path, int width, int height)
{
	const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!Layer->Readback_Ready(picture) && std::chrono::steady_clock::now() < end)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
	if (Layer->Take_Readback(picture, pixels.data(), static_cast<std::uint32_t>(width) * 4))
		PictureDump::Write_BGRA(path, width, height, pixels.data(), width * 4);
}

void W3DLayerFrame::Begin()
{
	if (FrameOpen)
		return;
	Layer->Begin_Frame();
	BufferTwins->Set_In_Frame(true);
	FrameOpen = true;
	++Opened;
}

void W3DLayerFrame::End()
{
	BufferTwins->Set_In_Frame(false);
	Layer->End_Frame();
	FrameOpen = false;
	++Ended;
}

void W3DLayerFrame::Abandon()
{
	if (!FrameOpen)
		return;
	Mirrors->Flush();
	End();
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
	if (gameWidth != SceneWidth || gameHeight != SceneHeight || WantedSamples != SceneSamples)
		Resize_Scene(gameWidth, gameHeight);
	Post->Resize(gameWidth, gameHeight, GlowSize);
	if (targetWidth != TargetWidth || targetHeight != TargetHeight)
	{
		Layer->Resize_Backbuffer(static_cast<std::uint32_t>(targetWidth), static_cast<std::uint32_t>(targetHeight));
		TargetWidth = targetWidth;
		TargetHeight = targetHeight;
	}

	Begin();
	Mirrors->Flush();
	if (oldFrame != nullptr && oldFrame->pixels != nullptr && oldFrame->width > 0 && oldFrame->height > 0)
		Upload_Picture(*oldFrame, OldFrame, OldFrameWidth, OldFrameHeight, "old frame");
	else
		oldFrame = nullptr;
	Render::PassDesc scene;
	scene.colorCount = 1;
	scene.color[0].texture = SceneColor;
	scene.color[0].load = Render::LoadAction::Clear;
	if (SceneResolved)
	{
		scene.color[0].store = Render::StoreAction::DontCare;
		scene.color[0].resolveTarget = SceneResolved;
	}
	scene.depth.texture = SceneDepth;
	scene.depth.depthLoad = Render::LoadAction::Clear;
	scene.depth.stencilLoad = Render::LoadAction::Clear;
	scene.depth.depthStore = Render::StoreAction::DontCare;
	scene.depth.stencilStore = Render::StoreAction::DontCare;
	scene.label = "scene";
	Layer->Begin_Pass(scene);
	Layer->End_Pass();

	const bool fromOldScene = OldScene != nullptr && OldScene->pixels != nullptr && OldScene->width > 0 && OldScene->height > 0;
	if (fromOldScene)
		Upload_Picture(*OldScene, OldSceneTexture, OldSceneWidth, OldSceneHeight, "old scene");
	const Render::TextureId postInput = fromOldScene ? OldSceneTexture : SceneResolved ? SceneResolved : SceneColor;
	const Render::TextureId postOutput = Post->Apply(postInput, PostSettings);
	const int postWidth = fromOldScene ? OldSceneWidth : gameWidth;
	const int postHeight = fromOldScene ? OldSceneHeight : gameHeight;

	const bool showOld = oldFrame != nullptr && OldFrame;
	const Render::TextureId shown = showOld ? OldFrame : postOutput;
	const int shownWidth = showOld ? OldFrameWidth : postWidth;
	const int shownHeight = showOld ? OldFrameHeight : postHeight;

	Render::ReadbackId picture;
	Render::ReadbackId postPicture;
	if (picturePath)
	{
		picture = Read_Shown(shown, shownWidth, shownHeight);
		if (fromOldScene)
			postPicture = Read_Shown(postOutput, postWidth, postHeight);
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
		Write_Picture(picture, *picturePath, shownWidth, shownHeight);
	if (postPicture)
	{
		std::string postPath = *picturePath;
		postPath.insert(postPath.size() - 4, "-post");
		Write_Picture(postPicture, postPath, postWidth, postHeight);
	}
}
