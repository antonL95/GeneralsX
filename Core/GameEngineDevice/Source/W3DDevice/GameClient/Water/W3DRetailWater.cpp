#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DRetailWaterReflection.h"
#include "RetailLiveWater.h"

#include "Common/GlobalData.h"
#include "Common/GameLOD.h"
#include "Common/RetailFileLayers.h"
#include "GameClient/Water.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DPictureDump.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/assetmgr.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/texture.h"
#include "WW3D2/w3dfxmaterial.h"
#include "d3dx8math.h"

#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <locale>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <sstream>
#include <thread>

namespace
{

template<class T>
struct Release
{
	void operator()(T *value) const { value->Release_Ref(); }
};

template<class T>
using Reference = std::unique_ptr<T, Release<T>>;

constexpr std::array<std::string_view, 5> pcaTextureNames{
	"WaterPCATexture1", "WaterPCATexture2", "WaterPCATexture3", "PCANoiseTexture", "PCAFrothTexture"
};

constexpr unsigned pcaBasisCount = 12;
constexpr float noShoreWaveCenter = 100000.0f;
constexpr float shoreWaveDepth = 100.0f;

using PcaFrame = std::array<RetailFX::Register, 10>;

struct PcaWater
{
	float speed = 0.0f;
	std::vector<PcaFrame> frames;
	std::array<Reference<TextureClass>, pcaTextureNames.size()> textures;

	PcaFrame sample(UnsignedInt elapsedFrames) const
	{
		const auto phase = std::fmod(static_cast<double>(elapsedFrames) * speed, static_cast<double>(frames.size()));
		const auto first = static_cast<size_t>(phase);
		const auto next = (first + 1) % frames.size();
		const auto fraction = static_cast<float>(phase - static_cast<double>(first));
		PcaFrame result{};
		for (size_t row = 0; row < result.size(); ++row)
			for (size_t channel = 0; channel < result[row].size(); ++channel)
				result[row][channel] = std::lerp(frames[first][row][channel], frames[next][row][channel], fraction);
		return result;
	}
};

struct WaterMaterial
{
	W3dFx::Material material;
	Reference<TextureClass> bump;
	Reference<TextureClass> environment;
	Reference<TextureClass> wave;
	std::optional<PcaWater> pca;
};

TextureClass *standingTexture(const WaterMaterial &water, W3DShroud &shroud, std::string_view name, bool usePca)
{
	if (name == "WaterBumpTexture")
		return water.bump.get();
	if (name == "WaterEnvTexture")
		return water.environment.get();
	if (name == "WaveTexture")
		return water.wave.get();
	if (name == "ShroudTexture")
		return shroud.getShroudTexture();
	if (usePca)
	{
		const auto property = std::find(pcaTextureNames.begin(), pcaTextureNames.end(), name);
		if (property != pcaTextureNames.end())
			return water.pca->textures[property - pcaTextureNames.begin()].get();
	}
	return nullptr;
}

const W3dFx::Material *findMaterial(RenderObjClass &object)
{
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		const auto *fx = static_cast<MeshClass &>(object).Peek_Model()->Peek_Fx_Materials();
		if (fx)
			for (const auto &material : fx->materials)
				if (material.effect == "watershader.fx")
					return &material;
	}
	for (int i = 0; i < object.Get_Num_Sub_Objects(); ++i)
	{
		const Reference<RenderObjClass> child(object.Get_Sub_Object(i));
		if (child)
			if (const auto *material = findMaterial(*child))
				return material;
	}
	return nullptr;
}

Reference<TextureClass> loadTexture(const std::string &name)
{
	if (name.empty() || name == "None")
		return {};
	return Reference<TextureClass>(WW3DAssetManager::Get_Instance()->Get_Texture(name.c_str()));
}

std::optional<PcaWater> loadPcaWater(const W3dFx::Material &material)
{
	auto name = material.get<std::string>(pcaTextureNames[0], {});
	const auto extension = name.find_last_of('.');
	if (extension == std::string::npos || !extension || name.find_first_of("/\\") != std::string::npos)
		return {};
	name.replace(extension, std::string::npos, ".basis");
	const auto path = "art/textures/" + name;
	auto file = std::unique_ptr<File, void (*)(File *)>(TheFileSystem->openFile(path.c_str(), File::READ | File::BINARY),
		[](File *value) { value->close(); });
	if (!file)
		return {};
	const Int size = file->size();
	if (size <= 0 || size > 1024 * 1024)
		return {};
	std::string content(static_cast<size_t>(size), '\0');
	if (file->read(content.data(), size) != size)
		return {};

	PcaWater result;
	std::istringstream input(std::move(content));
	input.imbue(std::locale::classic());
	std::string field;
	size_t frameCount = 0;
	if (!(input >> field >> frameCount) || field != "NumFrames:" || !frameCount ||
		frameCount > static_cast<size_t>(size) / ((pcaBasisCount + 1) * 3) ||
		!(input >> field >> result.speed) || field != "Speed:" ||
		!std::isfinite(result.speed) || result.speed < 0.0f)
		return {};

	result.frames.resize(frameCount);
	const auto readSamples = [&](std::string_view label, auto store) {
		if (!(input >> field) || field != label)
			return false;
		for (const auto axis : {0u, 2u, 1u})
			for (auto &frame : result.frames)
			{
				float value;
				if (!(input >> value) || !std::isfinite(value))
					return false;
				store(frame, axis, value / 255.0f);
			}
		return true;
	};
	if (!readSamples("Mean:", [](PcaFrame &frame, unsigned axis, float value) { frame[0][axis] = value; }))
		return {};
	for (unsigned basis = 0; basis < pcaBasisCount; ++basis)
	{
		if (!readSamples("Basis" + std::to_string(basis) + ':', [basis](PcaFrame &frame, unsigned axis, float value) {
			frame[1 + 3 * (basis / 4) + axis][basis % 4] = value;
		}))
			return {};
	}
	if (input >> field)
		return {};
	for (size_t i = 0; i < result.textures.size(); ++i)
	{
		result.textures[i] = loadTexture(material.get<std::string>(pcaTextureNames[i], {}));
		if (!result.textures[i])
			return {};
	}
	return result;
}

bool useUltraWater()
{
#if RTS_GENERALS
	return false;
#else
	const auto *settings = TheGameLODManager ? TheGameLODManager->getStaticRenderSettings() : nullptr;
	return settings && settings->m_waterQuality == 4;
#endif
}

std::optional<WaterMaterial> loadMaterial(const PolygonTrigger::StandingWaterSettings &settings)
{
	std::string name(settings.fxShader.str());
	if (const auto extension = name.find_last_of('.'); extension != std::string::npos)
		name.resize(extension);
	if (name.empty())
		return {};
	const Reference<RenderObjClass> object(WW3DAssetManager::Get_Instance()->Create_Render_Obj(name.c_str()));
	const auto *material = object ? findMaterial(*object) : nullptr;
	if (!material)
		return {};
	WaterMaterial result;
	result.material = *material;
	result.bump = loadTexture(material->get<std::string>("WaterBumpTexture", settings.bumpTexture.str()));
	result.environment = loadTexture(material->get<std::string>("WaterEnvTexture", settings.skyTexture.str()));
	result.wave = loadTexture(material->get<std::string>("WaveTexture", {}));
	if (material->technique == 5)
		result.pca = loadPcaWater(*material);
	if (!result.bump || !result.environment || !result.wave)
		return {};
	return result;
}

bool makeGeometry(const PolygonTrigger &polygon, std::vector<RetailFX::WaterVertex> &vertices,
	std::vector<uint16_t> &indices, bool pca)
{
	const float height = static_cast<float>(polygon.getPoint(0)->z);
	for (const auto &patch : polygon.getStandingWater()->patches)
	{
		const auto distance = [&](unsigned a, unsigned b) {
			return std::hypot(patch[a].x - patch[b].x, patch[a].y - patch[b].y);
		};
		const auto subdivisions = [](float size) {
			return static_cast<unsigned>(std::clamp(size / 20.0f, 1.0f, 192.0f));
		};
		const unsigned cols = subdivisions(std::max(distance(0, 1), distance(3, 2)));
		const unsigned rows = subdivisions(std::abs(patch[3].y - patch[0].y));
		const size_t base = vertices.size();
		if (base + (rows + 1) * (cols + 1) > 65536)
			return false;
		for (unsigned row = 0; row <= rows; ++row)
		{
			const float v = static_cast<float>(row) / static_cast<float>(rows);
			for (unsigned col = 0; col <= cols; ++col)
			{
				const float u = static_cast<float>(col) / static_cast<float>(cols);
				const float x = std::lerp(std::lerp(patch[0].x, patch[1].x, u), std::lerp(patch[3].x, patch[2].x, u), v);
				const float y = std::lerp(std::lerp(patch[0].y, patch[1].y, u), std::lerp(patch[3].y, patch[2].y, u), v);
				const auto ground = TheTerrainLogic->getGroundHeight(x, y);
				if (pca)
					vertices.push_back({x, y, height, {noShoreWaveCenter, noShoreWaveCenter, ground},
						{1.0f, 0.0f}, {shoreWaveDepth, 0.0f}});
				else
					vertices.push_back({x, y, height, {0.0f, 0.0f, ground}});
				if (row < rows && col < cols)
				{
					const auto a = static_cast<uint16_t>(base + row * (cols + 1) + col);
					const auto b = static_cast<uint16_t>(a + 1);
					const auto c = static_cast<uint16_t>(a + cols + 1);
					const auto d = static_cast<uint16_t>(c + 1);
					indices.insert(indices.end(), {a, d, c, a, b, d});
				}
			}
		}
	}
	return !indices.empty();
}

}

RetailFX::LiveWater::LiveWater(W3DLayerFrame &layer)
	: m_layer(layer), m_world(layer.Device(), layer.Device().Caps().depth24Stencil8
		? Render::PixelFormat::Depth24Stencil8 : Render::PixelFormat::Depth32FloatStencil8),
	  m_copy(layer.Device()), m_overlay(layer.Device())
{
}

void RetailFX::LiveWater::Begin_Frame(unsigned frame)
{
	m_frame = frame;
	m_standingSurfaces.clear();
	m_riverSurfaces.clear();
}

void RetailFX::LiveWater::Invalidate_Reflection()
{
	m_reflection.Begin();
	m_pendingWorld = {};
	m_copyRevision = m_worldRevision;
}

void RetailFX::LiveWater::Ensure_Reflection_Copy()
{
	if (!m_pendingWorld || m_copyRevision == m_worldRevision)
		return;
	std::string error;
	const auto sampled = m_copy.Draw(m_pendingWorld, m_pendingSize, m_pendingSize, m_pendingBounds, error);
	m_reflection.Set(m_pendingPlane, sampled);
	m_copyRevision = m_worldRevision;
	if (!sampled)
		std::fprintf(stderr, "TEST layer-water-reflection-refusal frame=%u reason=%s\n",
			m_frame, error.empty() ? "copy-pass" : error.c_str());
}

void RetailFX::LiveWater::Reset_Passes_If_Formats_Changed(const Render::TargetFormats &formats)
{
	if (formats.color[0] == m_formats.color[0] && formats.depth == m_formats.depth && formats.samples == m_formats.samples)
		return;
	for (auto &pass : m_standingPasses)
		pass.reset();
	for (auto &pass : m_riverPasses)
		pass.reset();
	m_formats = formats;
}

void RetailFX::LiveWater::Finish_Frame()
{
	if (!m_reflectionPicture)
		return;
	auto &device = m_layer.Device();
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	while (!device.Readback_Ready(m_reflectionPicture) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	std::vector<std::uint8_t> pixels(static_cast<std::size_t>(m_pictureSize) * m_pictureSize * 4);
	if (!device.Take_Readback(m_reflectionPicture, pixels.data(), m_pictureSize * 4))
		return;
	m_reflectionPicture = {};
	std::string path = PictureDump::Path(m_pictureFrame);
	path.insert(path.size() - 4, "-reflection-layer");
	PictureDump::Write_BGRA(path, m_pictureSize, m_pictureSize, pixels.data(), m_pictureSize * 4);
}

void RetailFX::LiveWater::Prepare_Standing(int polygonId, StandingVariant variant, float plane,
	const W3DLayerScene &scene, bool additive, bool needsReflection, const NativePass::WaterLayerProgram &program,
	const std::function<TextureClass *(std::string_view)> &findTexture)
{
	const auto refuse = [&](const char *why) {
		std::fprintf(stderr, "TEST layer-water-pca-refusal frame=%u polygon=%d plane=%g reason=%s\n",
			m_frame, polygonId, plane, why);
	};
	Render::TextureId reflection{};
	if (needsReflection)
	{
		Ensure_Reflection_Copy();
		reflection = RetailFileLayers::enabled() ? m_reflection.Current() : m_reflection.For_Plane(plane);
		if (!reflection || reflection.value == scene.color.value || reflection.value == scene.resolved.value)
			return refuse("reflection-unavailable");
	}

	const auto &formats = scene.formats;
	Reset_Passes_If_Formats_Changed(formats);
	PcaWaterSurface surface;
	auto &textures = m_layer.Textures();
	const auto bindTexture = [&](std::string_view name) -> std::optional<PcaWaterTexture> {
		auto *source = findTexture(name);
		if (!source)
			return {};
		if (!source->Is_Initialized())
			source->Init();
		if (source->Is_Missing_Texture())
			return {};
		auto *texture = source->Peek_D3D_Base_Texture();
		if (!texture)
			return {};
		if (!textures.Find(texture))
		{
			textures.Texture_Created(texture);
			textures.Texture_Named(texture, source->Get_Texture_Name().str());
		}
		const auto id = textures.Bind(texture);
		const auto *mirror = textures.Find(texture);
		if (!id || !mirror)
			return {};
		return PcaWaterTexture{id, mirror->plan.desc.kind};
	};
	if (!Bind_Pca_Water_Textures(surface, program.state, reflection, bindTexture, needsReflection))
		return refuse("texture-source");

	const std::size_t slot = static_cast<std::size_t>(variant) * 2u + (additive ? 1u : 0u);
	auto &pass = m_standingPasses[slot];
	if (!pass)
	{
		auto candidate = std::make_unique<RetailPcaWaterPass>(m_layer.Device());
		std::string error;
		const auto format = variant == StandingVariant::Pca
			? Render::EffectVertexFormat::PcaWater : Render::EffectVertexFormat::Water;
		const char *label = variant == StandingVariant::Pca ? "PCA water" : "standing water";
		std::array<std::uint32_t, 8> anisotropy{};
		const auto &snapshot = DX8Wrapper::State_Snapshots().Block(DX8Wrapper::Current_State_Snapshot());
		for (std::size_t i = 0; i < anisotropy.size(); ++i)
			anisotropy[i] = snapshot.Value(Render::Stage_State_Slot(i, D3DTSS_MAXANISOTROPY)).value_or(1u);
		if (!candidate->Setup(program.vertex, program.pixel, program.state, surface, formats, additive, error,
			format, label, true, anisotropy))
			return refuse(error.c_str());
		pass = std::move(candidate);
	}
	m_standingSurfaces.try_emplace(polygonId, PreparedSurface{std::move(surface), reflection, pass.get()});
}

void RetailFX::LiveWater::Draw_Standing(int polygonId, std::vector<WaterVertex> &vertices,
	std::vector<std::uint16_t> &indices, const Render::Viewport &viewport, const SetBinding &setBinding)
{
	const auto prepared = m_standingSurfaces.find(polygonId);
	if (prepared == m_standingSurfaces.end() || !m_layer.Active_Scene())
		return;
	auto &entry = prepared->second;
	auto &device = m_layer.Device();
	device.Set_Viewport(viewport);
	device.Set_Scissor({static_cast<int>(viewport.x), static_cast<int>(viewport.y),
		static_cast<unsigned>(viewport.width), static_cast<unsigned>(viewport.height)});
	entry.surface.vertices.swap(vertices);
	entry.surface.indices.swap(indices);
	const bool drawn = entry.pass->Draw(entry.surface, setBinding);
	entry.surface.indices.swap(indices);
	entry.surface.vertices.swap(vertices);
	if (!drawn)
		std::fprintf(stderr, "TEST layer-water-pca-refusal frame=%u polygon=%d reason=draw\n", m_frame, polygonId);
}

void RetailFX::LiveWater::Prepare_River(int polygonId, const W3DLayerScene &scene, bool additive,
	const NativePass::WaterLayerProgram &program, const std::function<TextureClass *(std::string_view)> &findTexture)
{
	const auto refuse = [&](const char *why) {
		std::fprintf(stderr, "TEST layer-water-river-refusal frame=%u polygon=%d reason=%s\n",
			m_frame, polygonId, why);
	};
	const auto &formats = scene.formats;
	Reset_Passes_If_Formats_Changed(formats);
	PcaWaterSurface surface;
	auto &textures = m_layer.Textures();
	const auto bindTexture = [&](std::string_view name) -> std::optional<PcaWaterTexture> {
		auto *source = findTexture(name);
		if (!source)
			return {};
		if (!source->Is_Initialized())
			source->Init();
		if (source->Is_Missing_Texture())
			return {};
		auto *texture = source->Peek_D3D_Base_Texture();
		if (!texture)
			return {};
		if (!textures.Find(texture))
		{
			textures.Texture_Created(texture);
			textures.Texture_Named(texture, source->Get_Texture_Name().str());
		}
		const auto id = textures.Bind(texture);
		const auto *mirror = textures.Find(texture);
		if (!id || !mirror)
			return {};
		return PcaWaterTexture{id, mirror->plan.desc.kind};
	};
	if (!Bind_Pca_Water_Textures(surface, program.state, {}, bindTexture, false))
		return refuse("texture-source");

	auto &pass = m_riverPasses[additive ? 1u : 0u];
	if (!pass)
	{
		auto candidate = std::make_unique<RetailPcaWaterPass>(m_layer.Device());
		std::string error;
		std::array<std::uint32_t, 8> anisotropy{};
		const auto &snapshot = DX8Wrapper::State_Snapshots().Block(DX8Wrapper::Current_State_Snapshot());
		for (std::size_t i = 0; i < anisotropy.size(); ++i)
			anisotropy[i] = snapshot.Value(Render::Stage_State_Slot(i, D3DTSS_MAXANISOTROPY)).value_or(1u);
		if (!candidate->Setup(program.vertex, program.pixel, program.state, surface, formats, additive, error,
			Render::EffectVertexFormat::RiverWater, "river water", false, anisotropy))
			return refuse(error.c_str());
		pass = std::move(candidate);
	}
	m_riverSurfaces.try_emplace(polygonId, PreparedSurface{std::move(surface), {}, pass.get()});
}

void RetailFX::LiveWater::Draw_River(int polygonId, std::span<const RiverWaterVertex> vertices,
	std::span<const std::uint16_t> indices, const Render::Viewport &viewport, const SetBinding &setBinding)
{
	const auto prepared = m_riverSurfaces.find(polygonId);
	if (prepared == m_riverSurfaces.end() || !m_layer.Active_Scene())
		return;
	auto &entry = prepared->second;
	auto &device = m_layer.Device();
	device.Set_Viewport(viewport);
	device.Set_Scissor({static_cast<int>(viewport.x), static_cast<int>(viewport.y),
		static_cast<unsigned>(viewport.width), static_cast<unsigned>(viewport.height)});
	if (!entry.pass->Draw_Raw(std::as_bytes(vertices), static_cast<std::uint32_t>(vertices.size()),
		indices, entry.surface.textures, setBinding))
		std::fprintf(stderr, "TEST layer-water-river-refusal frame=%u polygon=%d reason=draw\n", m_frame, polygonId);
}

void RetailFX::LiveWater::Draw_Reflection_Overlay(std::span<const std::array<float, 3>> positions,
	std::span<const std::uint16_t> indices, const std::array<float, 16> &view,
	const std::array<float, 16> &projection, const std::array<float, 16> &viewToTexture,
	const std::array<float, 4> &strength)
{
	const auto *scene = m_layer.Active_Scene();
	if (!scene || !m_pendingWorld || positions.empty() || indices.empty())
		return;
	ReflectionOverlayDraw draw;
	draw.reflection = m_pendingWorld;
	draw.positions = positions;
	draw.indices = indices;
	draw.view = view;
	draw.projection = projection;
	draw.viewToTexture = viewToTexture;
	draw.strength = strength;
	draw.formats = scene->formats;
	draw.viewport = {0.0f, 0.0f, static_cast<float>(scene->width), static_cast<float>(scene->height), 0.0f, 1.0f};
	draw.scissor = {0, 0, static_cast<std::uint32_t>(scene->width), static_cast<std::uint32_t>(scene->height)};
	std::string error;
	if (!m_overlay.Draw(draw, error))
		std::fprintf(stderr, "TEST layer-water-draw-refusal frame=%u kind=reflection-overlay reason=%s\n",
			m_frame, error.empty() ? "draw" : error.c_str());
}

bool RetailFX::LiveWater::Wants_Reflection() const
{
	return RetailFileLayers::enabled();
}

void RetailFX::LiveWater::Reflect(const ReflectionCamera &camera, float plane, const std::array<float, 4> &bounds, int size,
	const std::function<bool(const ReflectedSceneView &)> &drawWorld)
{
	if (!m_layer.Prepare_Reflection_World(m_frame))
	{
		std::fprintf(stderr, "TEST layer-water-reflection-refusal frame=%u reason=world-unavailable\n", m_frame);
		return;
	}
	const auto world = m_world.Draw(camera, plane, bounds, Render::FrontFace::Clockwise, size, size,
		[&](const ReflectedSceneView &view, Render::PixelFormat depth) {
			Render::TargetFormats formats;
			formats.color[0] = Render::PixelFormat::BGRA8;
			formats.colorCount = 1;
			formats.depth = depth;
			bool rendered = false;
			return m_layer.Draw_Reflection_World(formats, size, size, m_frame, [&] { rendered = drawWorld(view); }) && rendered;
		});
	m_pendingWorld = world;
	m_pendingBounds = bounds;
	m_pendingSize = size;
	m_pendingPlane = plane;
	++m_worldRevision;
	if (world)
	{
		if (!m_reflectionPicture && PictureDump::Wanted(m_frame))
		{
			m_pictureFrame = m_frame;
			m_pictureSize = static_cast<unsigned>(size);
			m_reflectionPicture = m_layer.Device().Read_Texture(world, {.width = m_pictureSize, .height = m_pictureSize});
		}
	}
	else
	{
		m_reflection.Begin();
		std::fprintf(stderr, "TEST layer-water-reflection-refusal frame=%u reason=world-pass\n", m_frame);
	}
}

struct HeldWaterGeometry
{
	HeldWaterGeometry() : serial(RetailFX::Next_Held_Serial()) {}
	~HeldWaterGeometry() { RetailFX::Release_Held_Array(serial); }
	HeldWaterGeometry(const HeldWaterGeometry &) = delete;
	HeldWaterGeometry &operator=(const HeldWaterGeometry &) = delete;

	std::uint64_t serial = 0;
	std::uint64_t generation = 0;
	std::vector<RetailFX::WaterVertex> vertices;
	std::vector<uint16_t> indices;

	void Note_Build(const std::vector<RetailFX::WaterVertex> &builtVertices, const std::vector<uint16_t> &builtIndices)
	{
		const auto same = [](const auto &a, const auto &b) {
			return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(a[0])) == 0;
		};
		if (generation != 0 && same(vertices, builtVertices) && same(indices, builtIndices))
			return;
		vertices = builtVertices;
		indices = builtIndices;
		++generation;
	}
};

struct PreparedWaterGeometry
{
	std::vector<RetailFX::WaterVertex> vertices;
	std::vector<uint16_t> indices;
	bool pca = false;
};

class RetailStandingWater
{
public:
	std::map<Int, HeldWaterGeometry> held;
	std::map<Int, PreparedWaterGeometry> preparedGeometry;
	UnsignedInt preparedFrame = 0;
	bool hasPreparedFrame = false;
	std::unique_ptr<RetailFX::NativePass> pass;
	std::unique_ptr<RetailFX::NativePass> fullPass;
	std::unique_ptr<RetailFX::NativePass> pcaPass;
	RetailFX::WaterReflectionImage reflection;
	std::optional<unsigned> reflectionRevision;
	bool reflectionReady = false;
	std::map<std::array<std::string, 3>, std::optional<WaterMaterial>> materials;
	std::optional<WaterMaterial> &load(const PolygonTrigger::StandingWaterSettings &settings)
	{
		auto [entry, inserted] = materials.try_emplace(
			std::array<std::string, 3>{settings.fxShader.str(), settings.bumpTexture.str(), settings.skyTexture.str()});
		if (inserted)
		{
			entry->second = loadMaterial(settings);
			if (!entry->second)
				std::fprintf(stderr, "[RetailFX] Could not load standing water material %s\n", settings.fxShader.str());
		}
		return entry->second;
	}
	bool drew = false;
	bool drewFull = false;
	bool drewPca = false;
	bool failed = false;
};

class RetailRiverWater
{
public:
	UnsignedInt preparedFrame = 0;
	bool hasPreparedFrame = false;
	std::unique_ptr<RetailFX::NativePass> pass;
	std::map<std::string, Reference<TextureClass>> textures;
	TextureClass *load(const AsciiString &name)
	{
		auto [entry, inserted] = textures.try_emplace(name.str());
		if (inserted)
			entry->second.reset(WW3DAssetManager::Get_Instance()->Get_Texture(name.str()));
		return entry->second.get();
	}
	std::vector<RetailFX::RiverWaterVertex> vertices;
	std::vector<uint16_t> indices;
	std::set<Int> traced;
};

void WaterRenderObjClass::loadRetailRiverWater(void *device)
{
	if (m_retailRiverWater)
		return;
	m_retailRiverWater = std::make_shared<RetailRiverWater>();
	if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/riverwater.fxo"))
		m_retailRiverWater->pass = RetailFX::NativePass::makeRiverWater(device, *effect, DX8Wrapper::Create_Effect_Shader9);
	if (!m_retailRiverWater->pass)
		std::fprintf(stderr, "[RetailFX] Could not load RiverWater Default_M\n");
}

void WaterRenderObjClass::loadRetailStandingWater(void *device)
{
	if (m_retailStandingWater)
		return;
	m_retailStandingWater = std::make_shared<RetailStandingWater>();
	if (const auto effect = RetailFX::loadEffectFile("shaders/compiled/watershader.fxo"))
	{
		m_retailStandingWater->pass = RetailFX::NativePass::makeWater(device, *effect, DX8Wrapper::Create_Effect_Shader9);
		m_retailStandingWater->fullPass = RetailFX::NativePass::makeFullWater(device, *effect, DX8Wrapper::Create_Effect_Shader9);
		m_retailStandingWater->pcaPass = RetailFX::NativePass::makePcaWater(device, *effect, DX8Wrapper::Create_Effect_Shader9);
	}
	if (!m_retailStandingWater->pass && !m_retailStandingWater->fullPass && !m_retailStandingWater->pcaPass)
		std::fprintf(stderr, "[RetailFX] Could not load WaterShader passes\n");
}

void WaterRenderObjClass::prepareRetailWater()
{
	if (!RetailFileLayers::enabled())
		return;
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return;
	const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	const bool hasFrame = TheGameLogic != nullptr;
	if (m_retailRiverWater)
	{
		m_retailRiverWater->preparedFrame = frame;
		m_retailRiverWater->hasPreparedFrame = hasFrame;
	}
	if (m_retailStandingWater)
	{
		m_retailStandingWater->preparedFrame = frame;
		m_retailStandingWater->hasPreparedFrame = hasFrame;
	}
	for (const PolygonTrigger *polygon = PolygonTrigger::getFirstPolygonTrigger(); polygon; polygon = polygon->getNext())
	{
		if (const auto *river = polygon->getRiverWater())
		{
			loadRetailRiverWater(device);
			m_retailRiverWater->preparedFrame = frame;
			m_retailRiverWater->hasPreparedFrame = hasFrame;
			for (const AsciiString *name : {&river->riverTexture, &river->noiseTexture, &river->opacityTexture, &river->sparklesTexture})
				if (!name->isEmpty())
					RetailFX::nativeTexture(m_retailRiverWater->load(*name));
		}
		if (const auto *standing = polygon->getStandingWater())
		{
			loadRetailStandingWater(device);
			m_retailStandingWater->preparedFrame = frame;
			m_retailStandingWater->hasPreparedFrame = hasFrame;
			if (auto &material = m_retailStandingWater->load(*standing))
			{
				for (auto *texture : {material->bump.get(), material->environment.get(), material->wave.get()})
					RetailFX::nativeTexture(texture);
				if (material->pca)
					for (const auto &texture : material->pca->textures)
						RetailFX::nativeTexture(texture.get());
				if (TheTerrainLogic)
				{
					const bool pca = m_retailStandingWater->pcaPass && material->pca && useUltraWater();
					auto &geom = m_retailStandingWater->preparedGeometry[polygon->getID()];
					if (geom.indices.empty() || geom.pca != pca)
					{
						geom.vertices.clear();
						geom.indices.clear();
						geom.pca = pca;
						makeGeometry(*polygon, geom.vertices, geom.indices, pca);
					}
				}
			}
		}
	}
}

void WaterRenderObjClass::prepareLayerStandingWater(const W3DLayerScene &scene)
{
	if (!m_layerWater || !m_layerWater->Wants_Reflection() || !TheTerrainRenderObject)
		return;
	auto *shroud = TheTerrainRenderObject->getShroud();
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!TheTerrainRenderObject->getMap() || !shroud || !device)
		return;
	const bool retailReflectionEnabled = !RetailFileLayers::enabled() || !TheWaterTransparency || TheWaterTransparency->m_reflectionOn;
	const bool reflectionAvailable = m_retailReflectionSourceValid && m_layerWater->Has_Reflection_Source() &&
		retailReflectionEnabled && TheGlobalData && TheGlobalData->isWaterReflections();
	for (const auto *polygon = PolygonTrigger::getFirstPolygonTrigger(); polygon; polygon = polygon->getNext())
	{
		if (const auto *settings = polygon->getStandingWater(); settings && polygon->getNumPoints() > 0)
		{
			loadRetailStandingWater(device);
			auto &runtime = *m_retailStandingWater;
			const auto &material = runtime.load(*settings);
			if (!material)
				continue;
			const bool usePca = runtime.pcaPass && material->pca && useUltraWater();
			const bool useFull = runtime.fullPass && material->material.technique == 1;
			const bool reflectionPlaneMatches = RetailFileLayers::enabled() || m_reflectionLevel == static_cast<Real>(polygon->getPoint(0)->z);
			const bool hasReflection = reflectionAvailable && reflectionPlaneMatches;
			const RetailFX::NativePass *chosenPass = nullptr;
			RetailFX::LiveWater::StandingVariant variant = RetailFX::LiveWater::StandingVariant::Plain;
			bool needsReflection = false;
			if (usePca && hasReflection)
			{
				chosenPass = runtime.pcaPass.get();
				variant = RetailFX::LiveWater::StandingVariant::Pca;
				needsReflection = true;
			}
			else if (useFull && hasReflection)
			{
				chosenPass = runtime.fullPass.get();
				variant = RetailFX::LiveWater::StandingVariant::Full;
				needsReflection = true;
			}
			else if (runtime.pass)
			{
				chosenPass = runtime.pass.get();
				variant = RetailFX::LiveWater::StandingVariant::Plain;
				needsReflection = false;
			}
			const auto program = chosenPass ? chosenPass->pcaLayerProgram() : std::nullopt;
			if (!program)
				continue;
			m_layerWater->Prepare_Standing(polygon->getID(), variant, static_cast<float>(polygon->getPoint(0)->z),
				scene, settings->additive, needsReflection, *program, [&](std::string_view name) {
					return standingTexture(*material, *shroud, name, variant == RetailFX::LiveWater::StandingVariant::Pca);
				});
		}
		else if (const auto *river = polygon->getRiverWater(); river && polygon->getNumPoints() > 0)
		{
			loadRetailRiverWater(device);
			auto &runtime = *m_retailRiverWater;
			const auto program = runtime.pass ? runtime.pass->pcaLayerProgram() : std::nullopt;
			if (!program)
				continue;
			const auto riverTex = [&](const AsciiString &name, TextureClass *fallback) -> TextureClass * {
				return name.isEmpty() ? fallback : runtime.load(name);
			};
			m_layerWater->Prepare_River(polygon->getID(), scene, river->additive, *program,
				[&](std::string_view name) -> TextureClass * {
					if (name == "ShroudTexture")
						return shroud->getShroudTexture();
					if (name == "RiverTexture")
						return riverTex(river->riverTexture, m_riverTexture);
					if (name == "NoiseTexture")
						return riverTex(river->noiseTexture, m_waterNoiseTexture);
					if (name == "OpacityTexture")
						return riverTex(river->opacityTexture, m_riverAlphaEdge);
					if (name == "SparklesTexture")
						return riverTex(river->sparklesTexture, m_waterSparklesTexture);
					return nullptr;
				});
		}
	}
}

bool WaterRenderObjClass::drawRetailRiverWater(const PolygonTrigger &polygon, Real vScale)
{
	const auto *settings = polygon.getRiverWater();
	const auto &banks = polygon.getImportedRiverBanks();
	const auto sections = banks.size() / 2;
	if (!settings || !m_pDev || !TheTerrainRenderObject ||
		banks.size() != static_cast<size_t>(polygon.getNumPoints()) || sections < 2 || banks.size() % 2)
		return false;
	auto *shroud = TheTerrainRenderObject->getShroud();
	if (!shroud || shroud->getTextureWidth() <= 0 || shroud->getTextureHeight() <= 0 ||
		shroud->getCellWidth() <= 0.0f || shroud->getCellHeight() <= 0.0f)
		return false;
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return false;

	loadRetailRiverWater(device);

	auto &runtime = *m_retailRiverWater;
	if (!runtime.pass || !runtime.hasPreparedFrame)
		return false;
	const auto texture = [&](const AsciiString &name, TextureClass *fallback) {
		if (name.isEmpty())
			return RetailFX::nativeTexture(fallback);
		return RetailFX::nativeTexture(runtime.load(name));
	};
	const auto accessTexture = [&](std::string_view name) -> void * {
		if (name == "ShroudTexture")
			return RetailFX::nativeTexture(shroud->getShroudTexture());
		if (name == "RiverTexture")
			return texture(settings->riverTexture, m_riverTexture);
		if (name == "NoiseTexture")
			return texture(settings->noiseTexture, m_waterNoiseTexture);
		if (name == "OpacityTexture")
			return texture(settings->opacityTexture, m_riverAlphaEdge);
		if (name == "SparklesTexture")
			return texture(settings->sparklesTexture, m_waterSparklesTexture);
		return nullptr;
	};

	D3DXMATRIX world, view, projection, inverseView, viewProjection;
	if (FAILED(m_pDev->GetTransform(D3DTS_VIEW, &view)) ||
		FAILED(m_pDev->GetTransform(D3DTS_PROJECTION, &projection)) ||
		!D3DXMatrixInverse(&inverseView, nullptr, &view))
		return false;
	D3DXMatrixIdentity(&world);
	D3DXMatrixMultiply(&viewProjection, &view, &projection);
	const float scaleU = 1.0f / (shroud->getCellWidth() * static_cast<float>(shroud->getTextureWidth()));
	const float scaleV = 1.0f / (shroud->getCellHeight() * static_cast<float>(shroud->getTextureHeight()));
	const RetailFX::Register shroudUV{scaleU, scaleV,
		(shroud->getCellWidth() - shroud->getDrawOriginX()) * scaleU,
		(shroud->getCellHeight() - shroud->getDrawOriginY()) * scaleV};
	const auto fog = RetailFX::fogBindings(m_pDev);
	const float time = static_cast<float>(runtime.preparedFrame) / static_cast<float>(LOGICFRAMES_PER_SECOND);
	const auto setBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> values, std::span<int>) {
		if (values.empty())
			return;
		const auto &name = binding.name;
		if (name == "WorldViewProjection")
			RetailFX::writeMatrix(values, viewProjection);
		else if (name == "World")
			RetailFX::writeMatrix(values, world);
		else if (name == "ViewI")
			RetailFX::writeMatrix(values, inverseView);
		else if (name == "Fog")
			std::copy_n(fog.begin(), std::min(fog.size(), values.size()), values.begin());
		else if (name == "Shroud")
			values[0] = shroudUV;
		else if (name == "Time")
			values[0][0] = time;
		else if (name == "UVScrollPerSecond")
			values[0] = {settings->uvScrollSpeed, settings->uvScrollSpeed, 0, 0};
		else if (name == "Opacity")
			values[0][3] = settings->opacity;
		else if (name == "IsAdditiveBlended")
			values[0][0] = settings->additive;
	};
	auto &vertices = runtime.vertices;
	auto &indices = runtime.indices;
	vertices.clear();
	indices.clear();
	vertices.reserve(banks.size());
	indices.reserve((sections - 1) * 6);
	const float scroll = static_cast<float>(std::fmod(static_cast<double>(settings->uvScrollSpeed) * time, 1.0));
	const auto color = settings->color;
	const uint32_t argb = D3DCOLOR_XRGB(color & 255u, (color >> 8) & 255u, (color >> 16) & 255u);
	const float height = static_cast<float>(polygon.getPoint(0)->z);
	for (size_t section = 0; section < sections; ++section)
	{
		const float v = vScale * static_cast<float>(section);
		const auto &inner = banks[sections + section];
		const auto &outer = banks[sections - 1 - section];
		vertices.push_back({{inner.x, inner.y, height}, argb, {0.5f, v - scroll}, {1.0f, v}});
		vertices.push_back({{outer.x, outer.y, height}, argb, {0.0f, v - scroll}, {0.0f, v}});
		if (section + 1 < sections)
		{
			const auto a = static_cast<uint16_t>(section * 2);
			const auto b = static_cast<uint16_t>(a + 1);
			const auto c = static_cast<uint16_t>(a + 2);
			const auto d = static_cast<uint16_t>(a + 3);
			indices.insert(indices.end(), {a, b, d, a, d, c});
		}
	}
	if (m_layerWater)
	{
		D3DVIEWPORT8 viewport{};
		if (SUCCEEDED(m_pDev->GetViewport(&viewport)))
			m_layerWater->Draw_River(polygon.getID(), vertices, indices,
				{static_cast<float>(viewport.X), static_cast<float>(viewport.Y), static_cast<float>(viewport.Width),
					static_cast<float>(viewport.Height), viewport.MinZ, viewport.MaxZ}, setBinding);
	}
	if (!runtime.pass->drawRiverWater(device, vertices, indices, setBinding, accessTexture))
		return false;
	DX8Wrapper::User_Pointer_Drawn("effect-river-water", {User_Pointer_Span(vertices)}, {User_Pointer_Span(indices)});
	if (std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS") && runtime.traced.insert(polygon.getID()).second)
		std::fprintf(stderr, "[RetailFX] Drew RiverWater Default_M (%s) sections=%zu opacity=%.3f scroll=%.3f additive=%d\n",
			polygon.getTriggerName().str(), sections, settings->opacity, settings->uvScrollSpeed, settings->additive);
	return true;
}

bool WaterRenderObjClass::drawRetailStandingWater(const PolygonTrigger &polygon)
{
	if (!RetailFileLayers::enabled() || !TheTerrainRenderObject)
		return false;
	auto *device = DX8Wrapper::Get_Effect_Device9();
	if (!device)
		return false;

	loadRetailStandingWater(device);

	auto &runtime = *m_retailStandingWater;
	if ((!runtime.pass && !runtime.fullPass && !runtime.pcaPass) || !runtime.hasPreparedFrame)
		return false;
	const auto &settings = *polygon.getStandingWater();
	auto &material = runtime.load(settings);
	if (!material)
		return false;
	auto &water = *material;
	const bool usePca = runtime.pcaPass && water.pca && useUltraWater();
	const bool useFull = runtime.fullPass && water.material.technique == 1;
	const bool retailReflectionEnabled = !RetailFileLayers::enabled() || !TheWaterTransparency || TheWaterTransparency->m_reflectionOn;
	const bool reflectionPlaneMatches = RetailFileLayers::enabled() || m_reflectionLevel == static_cast<Real>(polygon.getPoint(0)->z);
	const bool useLayerPca = RetailFX::Standing_Water_Uses_Pca(usePca,
		m_layerWater && m_layerWater->Has_Reflection_Source(), m_retailReflectionSourceValid,
		reflectionPlaneMatches, retailReflectionEnabled, TheGlobalData && TheGlobalData->isWaterReflections());
	void *reflection = nullptr;
	if ((useFull || usePca) && m_retailReflectionSourceValid && reflectionPlaneMatches &&
		retailReflectionEnabled && TheGlobalData && TheGlobalData->isWaterReflections())
	{
		if (runtime.reflectionRevision != m_reflectionRevision)
		{
			runtime.reflectionRevision = m_reflectionRevision;
			runtime.reflectionReady = runtime.reflection.prepare(device, RetailFX::nativeTexture(m_pReflectionTexture),
				{m_reflectionAreaMin.X, m_reflectionAreaMin.Y, m_reflectionAreaMax.X, m_reflectionAreaMax.Y});
		}
		if (runtime.reflectionReady)
			reflection = runtime.reflection.texture();
	}

	auto *shroud = TheTerrainRenderObject->getShroud();
	if (!shroud || !shroud->getShroudTexture() || shroud->getTextureWidth() <= 0 || shroud->getTextureHeight() <= 0 ||
		shroud->getCellWidth() <= 0.0f || shroud->getCellHeight() <= 0.0f)
		return false;
	const float scaleU = 1.0f / (shroud->getCellWidth() * static_cast<float>(shroud->getTextureWidth()));
	const float scaleV = 1.0f / (shroud->getCellHeight() * static_cast<float>(shroud->getTextureHeight()));
	const RetailFX::Register shroudUV{scaleU, scaleV,
		(shroud->getCellWidth() - shroud->getDrawOriginX()) * scaleU,
		(shroud->getCellHeight() - shroud->getDrawOriginY()) * scaleV};

	D3DXMATRIX view, projection, inverse, viewProjection, world;
	if (FAILED(m_pDev->GetTransform(D3DTS_VIEW, &view)) || FAILED(m_pDev->GetTransform(D3DTS_PROJECTION, &projection)) ||
		!D3DXMatrixInverse(&inverse, nullptr, &view))
		return false;
	D3DXMatrixMultiply(&viewProjection, &view, &projection);
	D3DXMatrixIdentity(&world);

	const auto fog = RetailFX::fogBindings(m_pDev);

	const auto *map = TheTerrainRenderObject->getMap();
	const float authoredDepth = map ? map->getRetailWaterMaxAlphaDepth() : -1.0f;
	const float authoredAlpha = map ? map->getRetailDeepWaterAlpha() : -1.0f;
	const float maxDepth = authoredDepth >= 0.0f ? authoredDepth :
		TheWaterTransparency ? TheWaterTransparency->m_transparentWaterDepth : 0.0f;
	const float time = static_cast<float>(runtime.preparedFrame) / static_cast<float>(LOGICFRAMES_PER_SECOND);
	const auto pcaFrame = (useLayerPca || (usePca && reflection))
		? std::optional(water.pca->sample(runtime.preparedFrame)) : std::nullopt;
	const auto setBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> values, std::span<int> booleans) {
		const auto name = std::string_view(binding.name);
		if (!booleans.empty())
		{
			if (name == "UseMySpecularDirection")
				booleans[0] = water.material.get<bool>(name, false);
			return;
		}
		if (values.empty())
			return;
		if (name == "WorldViewProjection")
			RetailFX::writeMatrix(values, viewProjection);
		else if (name == "World")
			RetailFX::writeMatrix(values, world);
		else if (name == "View")
			RetailFX::writeMatrix(values, view);
		else if (name == "Projection")
			RetailFX::writeMatrix(values, projection);
		else if (name == "ViewI")
			RetailFX::writeMatrix(values, inverse);
		else if (name == "PCA" && pcaFrame)
			std::copy_n(pcaFrame->begin(), std::min(pcaFrame->size(), values.size()), values.begin());
		else if (name == "Shroud")
			values[0] = shroudUV;
		else if (name == "Fog")
		{
			std::copy_n(fog.begin(), std::min(fog.size(), values.size()), values.begin());
		}
		else if (name == "DirectionalLight")
		{
			const auto count = std::min(values.size() / 2, static_cast<size_t>(TheGlobalData->m_numGlobalLights));
			for (size_t i = 0; i < count; ++i)
			{
				const auto &color = TheGlobalData->m_terrainDiffuse[i];
				const auto &direction = TheGlobalData->m_terrainLightPos[i];
				values[i * 2] = {color.red, color.green, color.blue, 0.0f};
				values[i * 2 + 1] = {-direction.x, -direction.y, -direction.z, 0.0f};
			}
		}
		else if (name == "Time")
			values[0][0] = time;
		else if (name == "MaxAlphaDepth")
			values[0][0] = maxDepth > 0.0f ? maxDepth : 1.0f;
		else if (name == "DeepWaterAlpha" && authoredAlpha >= 0.0f)
			values[0][0] = authoredAlpha;
		else if (name == "BlendUsingTerrainAlpha")
			values[0][0] = TheGlobalData->m_showSoftWaterEdge && maxDepth > 0.0f ? 1.0f : 0.0f;
		else if (const auto property = water.material.properties.find(name); property != water.material.properties.end())
		{
			if (const auto *scalar = std::get_if<float>(&property->second))
				values[0][0] = *scalar;
			else if (const auto *v = std::get_if<W3dFx::Float4>(&property->second))
				values[0] = *v;
			else if (const auto *v = std::get_if<W3dFx::Float3>(&property->second))
				std::copy(v->begin(), v->end(), values[0].begin());
			else if (const auto *v = std::get_if<W3dFx::Float2>(&property->second))
				std::copy(v->begin(), v->end(), values[0].begin());
		}
	};
	const auto getTexture = [&](std::string_view name) -> void * {
		if (name == "WaterReflectionTexture")
			return reflection;
		return RetailFX::nativeTexture(standingTexture(water, *shroud, name, pcaFrame.has_value()));
	};

	const auto preparedIt = runtime.preparedGeometry.find(polygon.getID());
	if (preparedIt == runtime.preparedGeometry.end() || preparedIt->second.indices.empty())
		return false;
	std::vector<RetailFX::WaterVertex> vertices = preparedIt->second.vertices;
	std::vector<uint16_t> indices = preparedIt->second.indices;
	if (preparedIt->second.pca && !pcaFrame.has_value())
	{
		for (auto &vertex : vertices)
		{
			vertex.terrain[0] = 0.0f;
			vertex.terrain[1] = 0.0f;
			vertex.uv[0] = 0.0f;
			vertex.uv[1] = 0.0f;
			vertex.wave[0] = 0.0f;
			vertex.wave[1] = 0.0f;
		}
	}
	else if (!preparedIt->second.pca && pcaFrame.has_value())
	{
		for (auto &vertex : vertices)
		{
			vertex.terrain[0] = noShoreWaveCenter;
			vertex.terrain[1] = noShoreWaveCenter;
			vertex.uv[0] = 1.0f;
			vertex.uv[1] = 0.0f;
			vertex.wave[0] = shoreWaveDepth;
			vertex.wave[1] = 0.0f;
		}
	}
	if (m_layerWater)
	{
		D3DVIEWPORT8 viewport{};
		if (SUCCEEDED(m_pDev->GetViewport(&viewport)))
			m_layerWater->Draw_Standing(polygon.getID(), vertices, indices,
				{static_cast<float>(viewport.X), static_cast<float>(viewport.Y), static_cast<float>(viewport.Width),
					static_cast<float>(viewport.Height), viewport.MinZ, viewport.MaxZ}, setBinding);
	}
	auto *heldObserver = RetailFX::Held_Array_Observer_For_Draw();
	HeldWaterGeometry *held = nullptr;
	bool geometryHeld = false;
	if (heldObserver)
	{
		held = &runtime.held[polygon.getID()];
		held->Note_Build(vertices, indices);
		geometryHeld = heldObserver->Held_Prepare(held->serial, held->generation, "effect-water", vertices.data(),
			static_cast<std::uint32_t>(vertices.size() * sizeof(vertices[0])), indices.data(),
			static_cast<std::uint32_t>(indices.size() * sizeof(indices[0])));
	}
	const auto countDraw = [&](bool fromHeld) {
		if (fromHeld)
			heldObserver->Held_Drawn(held->serial, "effect-water", (vertices.size() * sizeof(vertices[0])) + (indices.size() * sizeof(indices[0])));
		else
			DX8Wrapper::User_Pointer_Drawn("effect-water", {User_Pointer_Span(vertices)}, {User_Pointer_Span(indices)});
	};
	const bool pca = pcaFrame && runtime.pcaPass->drawWater(device, vertices, indices, setBinding, getTexture, settings.additive);
	if (pca)
		countDraw(geometryHeld);
	if (pcaFrame && !pca)
		for (auto &vertex : vertices)
			vertex.terrain[0] = vertex.terrain[1] = 0.0f;
	const bool laterHeld = geometryHeld && !(pcaFrame && !pca);
	const bool full = useFull && reflection && runtime.fullPass->drawWater(device, vertices, indices, setBinding, getTexture, settings.additive);
	if (full)
		countDraw(laterHeld);
	const bool plain = !pca && !full && runtime.pass && runtime.pass->drawWater(device, vertices, indices, setBinding, getTexture, settings.additive);
	if (plain)
		countDraw(laterHeld);
	const bool drawn = pca || full || plain;
	auto &reported = pca ? runtime.drewPca : full ? runtime.drewFull : runtime.drew;
	if (drawn && !reported)
	{
		std::fprintf(stderr, "[RetailFX] Drew WaterShader %s (%s)\n",
			pca ? "PCA_U" : full ? "BumpSpecular" : "BumpSpecular_M", settings.fxShader.str());
		if (std::getenv("GENERALSX_TRACE_RETAIL_EFFECTS"))
		{
			std::fprintf(stderr, "[RetailFX] Water reflection technique=%u type=%d source=%d enabled=%d plane=%g area=%d prepared=%d available=%d\n",
				static_cast<unsigned>(water.material.technique), static_cast<int>(m_waterType), m_retailReflectionSourceValid,
				TheGlobalData && TheGlobalData->isWaterReflections(), m_reflectionLevel, polygon.getPoint(0)->z,
				runtime.reflectionReady, static_cast<bool>(runtime.fullPass));
			const auto color = water.material.get<W3dFx::Float4>("MaterialColorDiffuse", {0.15f, 0.3f, 0.35f, 0.5f});
			const auto &light = TheGlobalData->m_terrainLightPos[0];
			std::fprintf(stderr,
				"[RetailFX] Water bump=%s environment=%s wave=%s diffuse=(%g,%g,%g,%g) legacyDiffuse=%08x "
				"maxAlphaDepth=%g deepAlpha=%g softEdge=%d lightToSurface=(%g,%g,%g)\n",
				water.bump->Get_Texture_Name().str(), water.environment->Get_Texture_Name().str(),
				water.wave->Get_Texture_Name().str(), color[0], color[1], color[2], color[3],
				static_cast<unsigned>(m_settings[m_tod].waterDiffuse), maxDepth, authoredAlpha,
				TheGlobalData->m_showSoftWaterEdge && maxDepth > 0.0f, light.x, light.y, light.z);
		}
		reported = true;
	}
	if (!drawn && !runtime.failed)
	{
		std::fprintf(stderr, "[RetailFX] Could not bind or draw WaterShader\n");
		runtime.failed = true;
	}
	return drawn;
}
