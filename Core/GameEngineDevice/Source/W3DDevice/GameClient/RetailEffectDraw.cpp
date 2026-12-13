#include "W3DDevice/GameClient/RetailEffectDraw.h"

#include "W3DDevice/GameClient/RetailEffectCapture.h"
#include "WW3D2/retailfxstate.h"

#if defined(__linux__) || defined(__APPLE__)
#include "WW3D2/layertexturehook.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/sortingrenderer.h"
#include <d3d9.h>
#endif

#include <algorithm>
#include <array>
#include <cstddef>
#include <initializer_list>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace RetailFX
{

#if defined(__linux__) || defined(__APPLE__)
namespace
{

template<typename Vertex>
constexpr bool matchesTable(Render::EffectVertexFormat format, std::initializer_list<std::size_t> offsets)
{
	const auto table = Render::Effect_Format(format);
	if (table.stride != sizeof(Vertex) || table.count != offsets.size())
		return false;
	std::uint32_t index = 0;
	for (const std::size_t offset : offsets)
		if (table.elements[index++].offset != offset)
			return false;
	return true;
}

static_assert(matchesTable<WaterVertex>(Render::EffectVertexFormat::Water, {0, offsetof(WaterVertex, terrain)}));
static_assert(matchesTable<WaterVertex>(Render::EffectVertexFormat::PcaWater,
	{0, offsetof(WaterVertex, terrain), offsetof(WaterVertex, uv), offsetof(WaterVertex, wave)}));
static_assert(matchesTable<RiverWaterVertex>(Render::EffectVertexFormat::RiverWater,
	{0, offsetof(RiverWaterVertex, color), offsetof(RiverWaterVertex, uv), offsetof(RiverWaterVertex, edge)}));
static_assert(matchesTable<TerrainVertex>(Render::EffectVertexFormat::Terrain,
	{0, offsetof(TerrainVertex, normal), offsetof(TerrainVertex, diffuse), offsetof(TerrainVertex, uv)}));
static_assert(matchesTable<TerrainVertex>(Render::EffectVertexFormat::ShadowTerrain,
	{0, offsetof(TerrainVertex, normal), offsetof(TerrainVertex, fill), offsetof(TerrainVertex, uv)}));
static_assert(matchesTable<NormalMappedVertex>(Render::EffectVertexFormat::Model,
	{0, offsetof(NormalMappedVertex, normal), offsetof(NormalMappedVertex, tangent), offsetof(NormalMappedVertex, bitangent),
	offsetof(NormalMappedVertex, uv)}));
static_assert(matchesTable<NormalMappedVertex>(Render::EffectVertexFormat::DefaultMesh,
	{0, offsetof(NormalMappedVertex, normal), offsetof(NormalMappedVertex, uv), offsetof(NormalMappedVertex, uv1),
	offsetof(NormalMappedVertex, color)}));
static_assert(matchesTable<VegetationVertex>(Render::EffectVertexFormat::Vegetation,
	{0, offsetof(VegetationVertex, normal), offsetof(VegetationVertex, uv), offsetof(VegetationVertex, sway),
	offsetof(VegetationVertex, color)}));

BYTE declarationType(Render::AttributeFormat format)
{
	switch (format)
	{
	case Render::AttributeFormat::Float1: return D3DDECLTYPE_FLOAT1;
	case Render::AttributeFormat::Float2: return D3DDECLTYPE_FLOAT2;
	case Render::AttributeFormat::Float3: return D3DDECLTYPE_FLOAT3;
	case Render::AttributeFormat::ColorBGRA8: return D3DDECLTYPE_D3DCOLOR;
	default: return D3DDECLTYPE_FLOAT4;
	}
}

BYTE declarationUsage(Render::VertexUsage usage)
{
	switch (usage)
	{
	case Render::VertexUsage::Normal: return D3DDECLUSAGE_NORMAL;
	case Render::VertexUsage::Color: return D3DDECLUSAGE_COLOR;
	case Render::VertexUsage::TexCoord: return D3DDECLUSAGE_TEXCOORD;
	case Render::VertexUsage::Tangent: return D3DDECLUSAGE_TANGENT;
	case Render::VertexUsage::Binormal: return D3DDECLUSAGE_BINORMAL;
	default: return D3DDECLUSAGE_POSITION;
	}
}

std::array<D3DVERTEXELEMENT9, Render::MaxEffectElements + 1> effectDeclaration(Render::EffectVertexFormat format)
{
	const auto table = Render::Effect_Format(format);
	std::array<D3DVERTEXELEMENT9, Render::MaxEffectElements + 1> declaration{};
	for (std::uint32_t index = 0; index < table.count; ++index)
	{
		const auto &element = table.elements[index];
		declaration[index] = {0, static_cast<WORD>(element.offset), declarationType(element.format), D3DDECLMETHOD_DEFAULT,
			declarationUsage(element.usage), static_cast<BYTE>(element.usageIndex)};
	}
	declaration[table.count] = D3DDECL_END();
	return declaration;
}

template<typename T>
struct Release
{
	void operator()(T *object) const { object->Release(); }
};

template<typename T>
using Com = std::unique_ptr<T, Release<T>>;

struct Sampler
{
	unsigned slot;
	std::string texture;
	std::vector<std::pair<std::uint32_t, std::uint32_t>> states;
	bool white = false;
};

std::optional<D3DRENDERSTATETYPE> renderState(uint32_t operation)
{
	switch (operation)
	{
		case 0: return D3DRS_ZENABLE;
		case 3: return D3DRS_ZWRITEENABLE;
		case 4: return D3DRS_ALPHATESTENABLE;
		case 6: return D3DRS_SRCBLEND;
		case 7: return D3DRS_DESTBLEND;
		case 8: return D3DRS_CULLMODE;
		case 9: return D3DRS_ZFUNC;
		case 10: return D3DRS_ALPHAREF;
		case 11: return D3DRS_ALPHAFUNC;
		case 13: return D3DRS_ALPHABLENDENABLE;
		case 14: return D3DRS_FOGENABLE;
		case 73: return D3DRS_COLORWRITEENABLE;
		default: return {};
	}
}

std::optional<Sampler> readSampler(const Effect &effect, const Binding &binding)
{
	const auto parameter = std::find_if(effect.parameters.begin(), effect.parameters.end(),
		[&](const auto &item) { return item.value.name == binding.name; });
	if (parameter == effect.parameters.end() || binding.count != 1)
		return {};
	Sampler sampler{binding.first, {}, {}};
	for (const auto &state : parameter->value.samplerStates)
	{
		if (state.operation == 164 && state.resourceUsage == ResourceUsage::Parameter)
			sampler.texture = state.parameterReference;
		else if (state.operation >= 165 && state.operation <= 175 && !state.resourceUsage && state.value.words.size() == 1)
			sampler.states.emplace_back(state.operation - 164, state.value.words[0]);
		else
			return {};
	}
	if (sampler.texture.empty())
		return {};
	return sampler;
}

class ScopedDeviceState
{
public:
	explicit ScopedDeviceState(IDirect3DDevice9 *device) : m_device(device)
	{
		IDirect3DVertexDeclaration9 *declaration = nullptr;
		IDirect3DVertexShader9 *vertex = nullptr;
		IDirect3DPixelShader9 *pixel = nullptr;
		IDirect3DVertexBuffer9 *stream = nullptr;
		IDirect3DIndexBuffer9 *indices = nullptr;
		m_valid = SUCCEEDED(device->GetVertexDeclaration(&declaration));
		m_valid = SUCCEEDED(device->GetVertexShader(&vertex)) && m_valid;
		m_valid = SUCCEEDED(device->GetPixelShader(&pixel)) && m_valid;
		m_valid = SUCCEEDED(device->GetStreamSource(0, &stream, &m_streamOffset, &m_streamStride)) && m_valid;
		m_valid = SUCCEEDED(device->GetIndices(&indices)) && m_valid;
		m_declaration.reset(declaration);
		m_vertex.reset(vertex);
		m_pixel.reset(pixel);
		m_stream.reset(stream);
		m_indices.reset(indices);
	}
	~ScopedDeviceState() { restore(); }
	ScopedDeviceState(const ScopedDeviceState &) = delete;
	ScopedDeviceState &operator=(const ScopedDeviceState &) = delete;

	bool valid() const { return m_valid; }

	IDirect3DVertexDeclaration9 *boundGeometryDeclaration(UINT stride) const
	{
		return m_stream && m_indices && m_streamStride == stride ? m_declaration.get() : nullptr;
	}

	bool setRenderState(D3DRENDERSTATETYPE state, DWORD value)
	{
		DWORD previous;
		if (FAILED(m_device->GetRenderState(state, &previous)))
			return false;
		if (previous == value)
			return true;
		m_renderStates.push_back({state, previous});
		return SUCCEEDED(m_device->SetRenderState(state, value));
	}

	bool setSamplerState(unsigned slot, D3DSAMPLERSTATETYPE state, DWORD value)
	{
		DWORD previous;
		if (FAILED(m_device->GetSamplerState(slot, state, &previous)))
			return false;
		if (previous == value)
			return true;
		m_samplerStates.push_back({slot, state, previous});
		return SUCCEEDED(m_device->SetSamplerState(slot, state, value));
	}

	bool setTexture(unsigned slot, IDirect3DBaseTexture9 *texture)
	{
		IDirect3DBaseTexture9 *previous = nullptr;
		if (FAILED(m_device->GetTexture(slot, &previous)))
			return false;
		Com<IDirect3DBaseTexture9> held(previous);
		if (previous == texture)
			return true;
		m_textures.emplace_back(slot, std::move(held));
		return SUCCEEDED(m_device->SetTexture(slot, texture));
	}

	bool setVertexConstants(RegisterRange range, const Registers &values)
	{
		return setFloats(range, values, m_vertexFloats,
			[this](UINT first, float *out, UINT count) { return m_device->GetVertexShaderConstantF(first, out, count); },
			[this](UINT first, const float *in, UINT count) { return m_device->SetVertexShaderConstantF(first, in, count); });
	}

	bool setPixelConstants(RegisterRange range, const Registers &values)
	{
		return setFloats(range, values, m_pixelFloats,
			[this](UINT first, float *out, UINT count) { return m_device->GetPixelShaderConstantF(first, out, count); },
			[this](UINT first, const float *in, UINT count) { return m_device->SetPixelShaderConstantF(first, in, count); });
	}

	bool setVertexBooleans(RegisterRange range, const Registers &values)
	{
		if (!range.count)
			return true;
		std::array<BOOL, 16> next{};
		std::copy_n(values.booleans.begin() + range.first, range.count, next.begin());
		if (FAILED(m_device->GetVertexShaderConstantB(range.first, m_booleans.data(), range.count)))
			return false;
		m_booleanRange = range;
		return SUCCEEDED(m_device->SetVertexShaderConstantB(range.first, next.data(), range.count));
	}

	bool restore()
	{
		if (std::exchange(m_restored, true) || !m_valid)
			return m_valid;
		bool restored = true;
		const auto apply = [&restored](HRESULT result) { restored = SUCCEEDED(result) && restored; };
		for (auto item = m_renderStates.rbegin(); item != m_renderStates.rend(); ++item)
			apply(m_device->SetRenderState(item->state, item->value));
		for (auto item = m_samplerStates.rbegin(); item != m_samplerStates.rend(); ++item)
			apply(m_device->SetSamplerState(item->slot, item->state, item->value));
		for (auto item = m_textures.rbegin(); item != m_textures.rend(); ++item)
			apply(m_device->SetTexture(item->first, item->second.get()));
		if (m_vertexFloats.range.count)
			apply(m_device->SetVertexShaderConstantF(m_vertexFloats.range.first,
				m_vertexFloats.values[m_vertexFloats.range.first].data(), m_vertexFloats.range.count));
		if (m_pixelFloats.range.count)
			apply(m_device->SetPixelShaderConstantF(m_pixelFloats.range.first,
				m_pixelFloats.values[m_pixelFloats.range.first].data(), m_pixelFloats.range.count));
		if (m_booleanRange.count)
			apply(m_device->SetVertexShaderConstantB(m_booleanRange.first, m_booleans.data(), m_booleanRange.count));
		apply(m_device->SetVertexDeclaration(m_declaration.get()));
		apply(m_device->SetVertexShader(m_vertex.get()));
		apply(m_device->SetPixelShader(m_pixel.get()));
		apply(m_device->SetStreamSource(0, m_stream.get(), m_streamOffset, m_streamStride));
		apply(m_device->SetIndices(m_indices.get()));
		return restored;
	}

private:
	struct RenderStateValue { D3DRENDERSTATETYPE state; DWORD value; };
	struct SamplerStateValue { unsigned slot; D3DSAMPLERSTATETYPE state; DWORD value; };
	struct SavedFloats
	{
		RegisterRange range;
		std::array<Register, 256> values;
	};

	template<typename Get, typename Set>
	static bool setFloats(RegisterRange range, const Registers &values, SavedFloats &saved, Get get, Set set)
	{
		if (!range.count)
			return true;
		if (FAILED(get(range.first, saved.values[range.first].data(), range.count)))
			return false;
		const auto differs = [&](unsigned index) {
			return std::memcmp(&saved.values[index], &values.floats[index], sizeof(Register)) != 0;
		};
		unsigned first = range.first, end = range.first + range.count;
		while (first < end && !differs(first))
			++first;
		while (end > first && !differs(end - 1))
			--end;
		saved.range = {first, end - first};
		return first == end || SUCCEEDED(set(first, values.floats[first].data(), end - first));
	}

	IDirect3DDevice9 *m_device;
	Com<IDirect3DVertexDeclaration9> m_declaration;
	Com<IDirect3DVertexShader9> m_vertex;
	Com<IDirect3DPixelShader9> m_pixel;
	Com<IDirect3DVertexBuffer9> m_stream;
	Com<IDirect3DIndexBuffer9> m_indices;
	UINT m_streamOffset = 0;
	UINT m_streamStride = 0;
	std::vector<RenderStateValue> m_renderStates;
	std::vector<SamplerStateValue> m_samplerStates;
	std::vector<std::pair<unsigned, Com<IDirect3DBaseTexture9>>> m_textures;
	SavedFloats m_vertexFloats;
	SavedFloats m_pixelFloats;
	std::array<BOOL, 16> m_booleans;
	RegisterRange m_booleanRange;
	bool m_valid = false;
	bool m_restored = false;
};

struct EffectBindings
{
	Registers vertex;
	Registers pixel;
	std::array<IDirect3DBaseTexture9 *, 16> textures{};
};

struct MeshDrawState
{
	bool alphaTest;
	bool alphaBlend;
	bool depthWrite;
	bool twoSided;
	BlendFactor srcBlend;
	BlendFactor dstBlend;
	uint8_t alphaRef;
	bool alphaTestLessEqual;

	bool operator==(const MeshDrawState &) const = default;
};

}

struct NativePass::Data
{
	Com<IDirect3DVertexShader9> vertex;
	Com<IDirect3DPixelShader9> pixel;
	Com<IDirect3DVertexDeclaration9> declaration;
	Com<IDirect3DTexture9> white;
	std::vector<std::pair<D3DRENDERSTATETYPE, DWORD>> states;
	std::vector<Sampler> samplers;
	Program vs;
	Program ps;
	std::optional<Program> riverBlend;
	std::optional<RetailShader::PassRecord> waterLayerState;
	bool useCategoryDepthAndCull = false;
	bool composite = false;
	std::string label;

	DWORD stateValue(D3DRENDERSTATETYPE type, DWORD fallback) const
	{
		for (const auto &[state, value] : states)
			if (state == type)
				return value;
		return fallback;
	}

	template <typename Vertex>
	CaptureDraw capture(std::span<const Vertex> vertices, std::span<const uint32_t> indices,
		std::optional<uint32_t> destBlend, bool twoSided) const
	{
		return CaptureDraw{label, {reinterpret_cast<const uint8_t *>(vertices.data()), vertices.size_bytes()},
			static_cast<uint32_t>(sizeof(Vertex)), indices, stateValue(D3DRS_ALPHATESTENABLE, FALSE) != FALSE,
			static_cast<uint8_t>(stateValue(D3DRS_ALPHAREF, 0)), stateValue(D3DRS_ALPHABLENDENABLE, FALSE) != FALSE,
			stateValue(D3DRS_SRCBLEND, D3DBLEND_ONE), destBlend ? *destBlend : stateValue(D3DRS_DESTBLEND, D3DBLEND_ZERO),
			twoSided, label};
	}

	bool draw(IDirect3DDevice9 *device, const SetBinding &setBinding,
		const std::function<void *(std::string_view)> &getTexture,
		const std::function<bool(ScopedDeviceState &)> &issueDraw, const CaptureDraw *capture = nullptr,
		UINT boundStride = 0);
	bool resolve(const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture,
		EffectBindings &bindings) const;
	bool drawResolved(IDirect3DDevice9 *device, const EffectBindings &bindings,
		const std::function<bool(ScopedDeviceState &)> &issueDraw, const CaptureDraw *capture,
		UINT boundStride, bool *submitted = nullptr) const;
	template<typename Set>
	bool applyMeshState(const Set &set, const MeshDrawState &mesh) const;
};

struct NativePass::PreparedSortedDraw
{
	const Data *pass;
	MeshDrawState state;
	EffectBindings bindings;
	std::array<Com<IDirect3DBaseTexture9>, 16> retainedTextures;
};

std::optional<NativePass::WaterLayerProgram> NativePass::pcaLayerProgram() const
{
	if (!m_data->waterLayerState)
		return std::nullopt;
	return WaterLayerProgram{m_data->vs, m_data->ps, *m_data->waterLayerState};
}

std::unique_ptr<NativePass> NativePass::makeWater(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::Water);
}

std::unique_ptr<NativePass> NativePass::makeFullWater(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::FullWater);
}

std::unique_ptr<NativePass> NativePass::makePcaWater(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::PcaWater);
}

std::unique_ptr<NativePass> NativePass::makeRiverWater(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::RiverWater);
}

std::unique_ptr<NativePass> NativePass::makeTerrain(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::Terrain);
}

std::unique_ptr<NativePass> NativePass::makeTerrainWithShadows(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::ShadowTerrain);
}

std::unique_ptr<NativePass> NativePass::makeNormalMapped(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::NormalMapped);
}

std::unique_ptr<NativePass> NativePass::makeShadowedNormalMapped(void *handle, const Effect &effect,
	CreateShader createShader, bool pointLight, bool fog)
{
	const unsigned variant = 1u | (pointLight ? 2u : 0u) | (fog ? 8u : 0u);
	return make(handle, effect, createShader, Kind::ShadowedNormalMapped, variant);
}

std::unique_ptr<NativePass> NativePass::makeNormalMappedComposite(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::NormalMappedComposite);
}

std::unique_ptr<NativePass> NativePass::makeDefaultMesh(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::DefaultMesh);
}

std::unique_ptr<NativePass> NativePass::makeVegetation(void *handle, const Effect &effect, CreateShader createShader)
{
	return make(handle, effect, createShader, Kind::Vegetation);
}

std::unique_ptr<NativePass> NativePass::make(void *handle, const Effect &effect, CreateShader createShader,
	Kind kind, unsigned pixelVariant)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	const bool shadowTerrain = kind == Kind::ShadowTerrain;
	const bool terrain = kind == Kind::Terrain || shadowTerrain;
	const bool shadowModel = kind == Kind::ShadowedNormalMapped;
	const bool composite = kind == Kind::NormalMappedComposite;
	const bool fullModel = shadowModel || composite;
	const bool model = kind == Kind::NormalMapped || fullModel;
	const bool defaultMesh = kind == Kind::DefaultMesh;
	const bool vegetation = kind == Kind::Vegetation;
	const bool fullWater = kind == Kind::FullWater;
	const bool pcaWater = kind == Kind::PcaWater;
	const bool river = kind == Kind::RiverWater;
	const std::string_view techniqueName = terrain || defaultMesh || vegetation || fullModel ? "Default" :
		model || river ? "Default_M" : pcaWater ? "PCA_U" : fullWater ? "BumpSpecular" : "BumpSpecular_M";
	const char *effectName = terrain ? "Terrain" : model ? "NormalMapped" :
		defaultMesh ? "DefaultW3D" : vegetation ? "Vegetation" : river ? "RiverWater" : "WaterShader";
	const auto technique = std::find_if(effect.techniques.begin(), effect.techniques.end(),
		[&](const auto &item) { return item.name == techniqueName; });
	if (!device || technique == effect.techniques.end() || technique->passes.size() != (fullModel ? 2u : 1u))
		return nullptr;
	auto data = std::make_unique<Data>();
	data->useCategoryDepthAndCull = defaultMesh;
	data->composite = composite;
	data->label = std::string(effectName) + ":" + std::string(techniqueName) + "/" + (composite ? "1" : "0");
	if (shadowModel)
		data->label += "v" + std::to_string(pixelVariant);
	for (const auto &state : technique->passes[composite ? 1 : 0].states)
	{
		if (state.operation == 146 || state.operation == 147)
		{
			const bool vertex = state.operation == 146;
			const auto type = vertex ? ValueType::VertexShader : ValueType::PixelShader;
			if (state.value.type != type)
				return nullptr;
			const std::vector<uint8_t> *bytes = &state.resource;
			if (state.resourceUsage == ResourceUsage::ArraySelector)
			{
				const std::string_view array = terrain && !vertex ? "PSDefault_Array" :
					composite ? (vertex ? "VS1_Array" : "PS1_Array") :
					shadowModel ? (vertex ? "VS_Array" : "PS_Array") :
					model ? (vertex ? "VS_M_Array" : "PS_M_Array") :
					defaultMesh ? (vertex ? "VS_Array" : "PS_Array") : vegetation && !vertex ? "PS_Array" :
						fullWater && !vertex ? "PSBumpSpecular_Array" : pcaWater && !vertex ? "PSPCAUltra_Array" : "";
				const unsigned variant = terrain ? (shadowTerrain ? 9 : 4) :
					vertex || vegetation || fullWater || pcaWater ? 0 : shadowModel ? pixelVariant : defaultMesh ? 37 : 1;
				if (array.empty() || state.parameterReference != array)
					return nullptr;
				const auto parameter = std::find_if(effect.parameters.begin(), effect.parameters.end(),
					[&](const auto &item) { return item.value.name == state.parameterReference; });
				if (parameter == effect.parameters.end() || parameter->value.elements.size() <= variant)
					return nullptr;
				const auto object = parameter->value.elements[variant].object;
				if (!object || *object >= effect.objects.size())
					return nullptr;
				bytes = &effect.objects[*object];
			}
			else if (state.resourceUsage != ResourceUsage::Program)
				return nullptr;
			auto shader = readProgram(*bytes, vertex);
			if (!shader)
			{
				std::fprintf(stderr, "[RetailFX] Unsupported %s %s bytecode\n", effectName, vertex ? "vertex" : "pixel");
				return nullptr;
			}
			(vertex ? data->vs : data->ps) = std::move(*shader);
		}
		else if (river && state.operation == 7 && state.resourceUsage == ResourceUsage::Program && !state.index)
		{
			if (data->riverBlend)
				return nullptr;
			data->riverBlend = readStateProgram(state.resource);
			if (!data->riverBlend)
				return nullptr;
		}
		else
		{
			const auto native = renderState(state.operation);
			if (state.resourceUsage == ResourceUsage::Program &&
				((terrain && (state.operation == 3 || state.operation == 13)) || (vegetation && state.operation == 13) ||
				 (model && (state.operation == 4 || state.operation == 13 || state.operation == 14 || state.operation == 16)) ||
				 (defaultMesh && (state.operation == 3 || state.operation == 4 || state.operation == 6 ||
					state.operation == 7 || state.operation == 8 || state.operation == 13 ||
					(state.operation >= 165 && state.operation <= 171)))))
				continue;
			if (!native || state.index || state.resourceUsage || state.value.words.size() != 1)
			{
				std::fprintf(stderr, "[RetailFX] Unsupported %s state %u\n", effectName, state.operation);
				return nullptr;
			}
			data->states.emplace_back(*native, state.value.words[0]);
		}
	}
	if (data->vs.tokens.empty() || data->ps.tokens.empty() || (river && !data->riverBlend))
		return nullptr;
	for (const auto &binding : data->ps.bindings)
	{
		if (binding.bank != 3)
			continue;
		auto sampler = readSampler(effect, binding);
		if (!sampler)
		{
			std::fprintf(stderr, "[RetailFX] Unsupported %s sampler %s\n", effectName, binding.name.c_str());
			return nullptr;
		}
		sampler->white = terrain && sampler->texture == "ShroudTexture";
		data->samplers.push_back(std::move(*sampler));
	}
	if (kind == Kind::Water || fullWater || pcaWater || river)
	{
		std::string error;
		std::vector<State> filteredStates;
		const auto &sourceStates = technique->passes.front().states;
		if (river)
		{
			filteredStates.reserve(sourceStates.size());
			for (const auto &state : sourceStates)
				if (!(state.operation == 7 && state.resourceUsage == ResourceUsage::Program && !state.index))
					filteredStates.push_back(state);
		}
		if (auto inputs = stateInputs(river ? filteredStates : sourceStates, error))
		{
			auto record = RetailShader::decodePass(*inputs);
			if (river)
			{
				record.state.blend = true;
				record.state.colorOperation = RetailShader::BlendOperation::Add;
				record.state.separateAlpha = false;
			}
			for (const auto &binding : data->ps.bindings)
			{
				if (binding.bank != 3)
					continue;
				const auto parameter = std::find_if(effect.parameters.begin(), effect.parameters.end(),
					[&](const auto &item) { return item.value.name == binding.name; });
				if (parameter == effect.parameters.end())
					break;
				auto samplerInputs = stateInputs(parameter->value.samplerStates, error);
				if (!samplerInputs)
					break;
				auto sampler = RetailShader::decodeSampler(*samplerInputs, record.notes, record.deferred);
				record.samplers.emplace_back(binding.first, std::move(sampler));
			}
			if (record.samplers.size() == data->samplers.size() && record.deferred.empty() &&
				std::none_of(record.notes.begin(), record.notes.end(), [](const auto &note) {
					return note.disposition == RetailShader::Disposition::Unsupported;
				}))
				data->waterLayerState = std::move(record);
		}
	}
	const auto format = terrain ? (shadowTerrain ? Render::EffectVertexFormat::ShadowTerrain : Render::EffectVertexFormat::Terrain) :
		model ? Render::EffectVertexFormat::Model : defaultMesh ? Render::EffectVertexFormat::DefaultMesh :
		vegetation ? Render::EffectVertexFormat::Vegetation : river ? Render::EffectVertexFormat::RiverWater :
		pcaWater ? Render::EffectVertexFormat::PcaWater : Render::EffectVertexFormat::Water;
	const auto declaration = effectDeclaration(format);
	IDirect3DVertexDeclaration9 *decl = nullptr;
	if (FAILED(device->CreateVertexDeclaration(declaration.data(), &decl)))
		return nullptr;
	data->declaration.reset(decl);
	data->vertex.reset(static_cast<IDirect3DVertexShader9 *>(createShader(true, data->vs.tokens.data())));
	data->pixel.reset(static_cast<IDirect3DPixelShader9 *>(createShader(false, data->ps.tokens.data())));
	if (!data->vertex || !data->pixel)
	{
		std::fprintf(stderr, "[RetailFX] D3D9 rejected %s shader creation\n", effectName);
		return nullptr;
	}
	return std::unique_ptr<NativePass>(new NativePass(std::move(data)));
}

bool NativePass::drawWater(void *handle, std::span<const WaterVertex> vertices, std::span<const uint16_t> indices,
	const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture, bool additive)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	if (vertices.empty() || indices.empty())
		return false;
	std::vector<uint32_t> wideIndices;
	std::optional<CaptureDraw> capture;
	static const bool captureDraw = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") != nullptr;
	if (captureDraw)
	{
			wideIndices.assign(indices.begin(), indices.end());
		capture = m_data->capture(vertices, wideIndices, additive ? std::optional<uint32_t>(D3DBLEND_ONE) : std::nullopt, true);
	}
	return m_data->draw(device, setBinding, getTexture, [&](ScopedDeviceState &state) {
		if (!state.setRenderState(D3DRS_CULLMODE, D3DCULL_NONE) ||
			(additive && !state.setRenderState(D3DRS_DESTBLEND, D3DBLEND_ONE)))
			return false;
		return SUCCEEDED(device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices.size()),
			static_cast<UINT>(indices.size() / 3), indices.data(), D3DFMT_INDEX16, vertices.data(), sizeof(WaterVertex)));
	}, capture ? &*capture : nullptr);
}

bool NativePass::drawRiverWater(void *handle, std::span<const RiverWaterVertex> vertices, std::span<const uint16_t> indices,
	const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	if (vertices.empty() || indices.empty() || !m_data->riverBlend)
		return false;
	Registers blend;
	if (!fillRegisters(*m_data->riverBlend, setBinding, blend))
		return false;
	const float destination = blend.floats[0][0];
	if (destination != static_cast<float>(D3DBLEND_ONE) && destination != static_cast<float>(D3DBLEND_INVSRCALPHA))
		return false;
	std::vector<uint32_t> wideIndices;
	std::optional<CaptureDraw> capture;
	static const bool captureDraw = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") != nullptr;
	if (captureDraw)
	{
		wideIndices.assign(indices.begin(), indices.end());
		capture = m_data->capture(vertices, wideIndices, static_cast<uint32_t>(destination), false);
	}
	return m_data->draw(device, setBinding, getTexture, [&](ScopedDeviceState &state) {
		return state.setRenderState(D3DRS_DESTBLEND, static_cast<DWORD>(destination)) &&
			state.setRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD) &&
			state.setRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE) &&
			SUCCEEDED(device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices.size()),
				static_cast<UINT>(indices.size() / 3), indices.data(), D3DFMT_INDEX16, vertices.data(), sizeof(RiverWaterVertex)));
	}, capture ? &*capture : nullptr);
}

bool NativePass::drawTerrain(void *handle, std::span<const TerrainVertex> base, std::span<const uint32_t> baseIndices,
	std::span<const TerrainVertex> blend, std::span<const uint32_t> blendIndices,
	const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture,
	std::span<const TerrainVertex> third, std::span<const uint32_t> thirdIndices, void *thirdAtlas)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	if (base.empty() || baseIndices.empty() || (!thirdIndices.empty() && (!thirdAtlas || third.empty())))
		return false;
	std::optional<CaptureDraw> capture;
	static const bool captureDraw = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") != nullptr;
	if (captureDraw)
	{
		capture = m_data->capture(base, baseIndices, std::nullopt, false);
		capture->alphaBlend = false;
	}
	return m_data->draw(device, setBinding, getTexture, [&](ScopedDeviceState &state) {
		const auto draw = [&](auto vertices, auto indices) {
			return SUCCEEDED(device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices.size()),
				static_cast<UINT>(indices.size() / 3), indices.data(), D3DFMT_INDEX32, vertices.data(), sizeof(TerrainVertex)));
		};
		if (!state.setRenderState(D3DRS_COLORWRITEENABLE, 7u) ||
			!state.setRenderState(D3DRS_ZWRITEENABLE, FALSE) ||
			!state.setRenderState(D3DRS_DEPTHBIAS, std::bit_cast<uint32_t>(-0.000001f)) ||
			!state.setRenderState(D3DRS_ALPHABLENDENABLE, FALSE) || !draw(base, baseIndices))
			return false;
		if ((!blendIndices.empty() || !thirdIndices.empty()) && !state.setRenderState(D3DRS_ALPHABLENDENABLE, TRUE))
			return false;
		if (!blendIndices.empty() && !draw(blend, blendIndices))
			return false;
		if (!thirdIndices.empty() && (!state.setTexture(0, static_cast<IDirect3DBaseTexture9 *>(thirdAtlas)) ||
			!draw(third, thirdIndices)))
			return false;
		return true;
	}, capture ? &*capture : nullptr);
}

bool NativePass::drawVegetation(void *handle, std::span<const VegetationVertex> vertices, std::span<const uint16_t> indices,
	const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	if (vertices.empty() || indices.empty())
		return false;
	std::vector<uint32_t> wideIndices;
	std::optional<CaptureDraw> capture;
	static const bool captureDraw = std::getenv("GENERALSX_CAPTURE_RETAIL_DRAW") != nullptr;
	if (captureDraw)
	{
		wideIndices.assign(indices.begin(), indices.end());
		capture = m_data->capture(vertices, wideIndices, std::nullopt, true);
		capture->alphaBlend = false;
	}
	return m_data->draw(device, setBinding, getTexture, [&](ScopedDeviceState &state) {
		return state.setRenderState(D3DRS_ALPHABLENDENABLE, FALSE) &&
			state.setRenderState(D3DRS_CULLMODE, D3DCULL_NONE) &&
			SUCCEEDED(device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices.size()),
				static_cast<UINT>(indices.size() / 3), indices.data(), D3DFMT_INDEX16, vertices.data(), sizeof(VegetationVertex)));
	}, capture ? &*capture : nullptr);
}

bool NativePass::Data::draw(IDirect3DDevice9 *device, const SetBinding &setBinding,
	const std::function<void *(std::string_view)> &getTexture, const std::function<bool(ScopedDeviceState &)> &issueDraw,
	const CaptureDraw *capture, UINT boundStride)
{
	EffectBindings bindings;
	return device && resolve(setBinding, getTexture, bindings) &&
		drawResolved(device, bindings, issueDraw, capture, boundStride);
}

bool NativePass::Data::resolve(const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture,
	EffectBindings &bindings) const
{
	if (!fillRegisters(vs, setBinding, bindings.vertex) || !fillRegisters(ps, setBinding, bindings.pixel))
		return false;

	for (const auto &sampler : samplers)
	{
		auto *texture = sampler.white ? white.get() : static_cast<IDirect3DBaseTexture9 *>(getTexture(sampler.texture));
		if (!texture && sampler.texture == "CloudTexture")
			texture = white.get();
		if (!texture && !sampler.white && sampler.texture != "CloudTexture")
			return false;
		bindings.textures[sampler.slot] = texture;
	}
	return true;
}

bool NativePass::Data::drawResolved(IDirect3DDevice9 *device, const EffectBindings &bindings,
	const std::function<bool(ScopedDeviceState &)> &issueDraw, const CaptureDraw *capture, UINT boundStride,
	bool *submitted) const
{
	ScopedDeviceState saved(device);
	if (!saved.valid())
		return false;
	auto *drawDeclaration = boundStride ? saved.boundGeometryDeclaration(boundStride) : declaration.get();
	if (!drawDeclaration)
		return false;

	if (capture && captureWanted(*capture))
	{
		std::vector<CaptureSampler> captured;
		for (const auto &sampler : samplers)
		{
			CaptureSampler entry{sampler.slot, {}, bindings.textures[sampler.slot]};
			for (const auto &[state, value] : sampler.states)
				entry.states.emplace_back(state, value);
			captured.push_back(std::move(entry));
		}
		writeCapture(device, drawDeclaration, *capture, vs, ps, bindings.vertex, bindings.pixel, captured);
	}

	const bool ready = [&] {
		for (const auto &[state, value] : states)
			if (!saved.setRenderState(state, value))
				return false;
		for (const auto &sampler : samplers)
		{
			if (!saved.setTexture(sampler.slot, bindings.textures[sampler.slot]))
				return false;
			for (const auto &[state, value] : sampler.states)
				if (!saved.setSamplerState(sampler.slot, static_cast<D3DSAMPLERSTATETYPE>(state), value))
					return false;
		}
		return SUCCEEDED(device->SetVertexDeclaration(drawDeclaration)) &&
			SUCCEEDED(device->SetVertexShader(vertex.get())) &&
			SUCCEEDED(device->SetPixelShader(pixel.get())) &&
			saved.setVertexConstants(vs.floatReads, bindings.vertex) &&
			saved.setVertexBooleans(vs.booleanReads, bindings.vertex) &&
			saved.setPixelConstants(ps.floatReads, bindings.pixel);
	}();
	const bool drawn = ready && issueDraw(saved);
	if (submitted)
		*submitted = drawn;
	const bool restored = saved.restore();
	return drawn && restored;
}

D3DBLEND toD3DBlend(BlendFactor factor)
{
	switch (factor)
	{
		case BlendFactor::Zero: return D3DBLEND_ZERO;
		case BlendFactor::One: return D3DBLEND_ONE;
		case BlendFactor::SrcColor: return D3DBLEND_SRCCOLOR;
		case BlendFactor::InvSrcColor: return D3DBLEND_INVSRCCOLOR;
		case BlendFactor::SrcAlpha: return D3DBLEND_SRCALPHA;
		case BlendFactor::InvSrcAlpha: return D3DBLEND_INVSRCALPHA;
		case BlendFactor::DestColor: return D3DBLEND_DESTCOLOR;
	}
	return D3DBLEND_SRCALPHA;
}

template<typename Set>
bool NativePass::Data::applyMeshState(const Set &set, const MeshDrawState &mesh) const
{
	const bool blend = mesh.alphaBlend || composite;
	return set(D3DRS_ALPHATESTENABLE, mesh.alphaTest ? TRUE : FALSE) &&
		(!mesh.alphaTest || (set(D3DRS_ALPHAREF, mesh.alphaRef) &&
			set(D3DRS_ALPHAFUNC, mesh.alphaTestLessEqual ? D3DCMP_LESSEQUAL : D3DCMP_GREATEREQUAL))) &&
		set(D3DRS_ALPHABLENDENABLE, blend ? TRUE : FALSE) &&
		(!blend || (set(D3DRS_BLENDOP, D3DBLENDOP_ADD) && set(D3DRS_SEPARATEALPHABLENDENABLE, FALSE))) &&
		(!mesh.alphaBlend || (set(D3DRS_SRCBLEND, toD3DBlend(mesh.srcBlend)) &&
			set(D3DRS_DESTBLEND, toD3DBlend(mesh.dstBlend)))) &&
		set(D3DRS_FOGENABLE, FALSE) &&
		(!(useCategoryDepthAndCull || mesh.alphaBlend) || set(D3DRS_ZWRITEENABLE, mesh.depthWrite ? TRUE : FALSE)) &&
		(!(useCategoryDepthAndCull || mesh.twoSided) || set(D3DRS_CULLMODE, mesh.twoSided ? D3DCULL_NONE : D3DCULL_CW));
}

static bool drawSortedRange(IDirect3DDevice9 *device, const SortedRetailEffectRange &range)
{
	return SUCCEEDED(device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, range.baseVertex, range.minVertex,
		range.vertexCount, range.startIndex, range.polygonCount));
}

bool NativePass::drawNormalMapped(void *handle, std::span<const NormalMappedVertex> vertices, std::span<const uint32_t> indices,
	const SetBinding &setBinding, const std::function<void *(std::string_view)> &getTexture,
	bool alphaTest, bool alphaBlend, bool depthWrite, bool twoSided,
	BlendFactor srcBlend, BlendFactor dstBlend, uint8_t alphaRef, bool alphaTestLessEqual, std::string_view label,
	const SortedRetailEffectRange *sorted, const LayerMeshSource *layerSource, bool layerOnly)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	if (!sorted && (vertices.empty() || indices.empty()))
		return false;
	const MeshDrawState mesh{alphaTest, alphaBlend, depthWrite, twoSided, srcBlend, dstBlend, alphaRef, alphaTestLessEqual};
	auto *observer = layerSource && !sorted ? Layer_Mesh_Observer_For_Draw() : nullptr;
	const bool resolved = !layerOnly || (observer && observer->Wants_Legacy_Registers());
	if (!layerOnly && !device)
		return false;
	const auto submitLayer = [&](const Registers &vertexRegs, const Registers &pixelRegs) {
		if (!observer)
			return false;
		static thread_local std::vector<std::pair<std::uint32_t, std::uint32_t>> states;
		states.assign(m_data->states.begin(), m_data->states.end());
		m_data->applyMeshState([&](D3DRENDERSTATETYPE type, DWORD value) {
			if (type != D3DRS_SEPARATEALPHABLENDENABLE)
				states.emplace_back(type, value);
			return true;
		}, mesh);
		std::array<LayerMeshSampler, std::tuple_size_v<decltype(EffectBindings::textures)>> samplers;
		std::size_t count = 0;
		for (const auto &sampler : m_data->samplers)
		{
			const void *texture = sampler.white ? nullptr : layerSource->texture(sampler.texture);
			const bool white = !texture && (sampler.white || sampler.texture == "CloudTexture");
			if (!texture && !white)
				return false;
			samplers[count++] = {sampler.slot, texture, sampler.states, white};
		}
		return observer->Effect_Mesh_Draw({*layerSource, vertices, indices, m_data->vs, m_data->ps,
			vertexRegs, pixelRegs, states, {samplers.data(), count}, m_data->label.c_str(), m_data->useCategoryDepthAndCull});
	};
	if (!resolved)
	{
		static const Registers emptyRegisters;
		return submitLayer(emptyRegisters, emptyRegisters);
	}
	EffectBindings bindings;
	if (!m_data->resolve(setBinding, getTexture, bindings))
		return false;
	if (layerOnly)
		return submitLayer(bindings.vertex, bindings.pixel);
	CaptureDraw capture{label,
		{reinterpret_cast<const uint8_t *>(vertices.data()), vertices.size_bytes()},
		static_cast<uint32_t>(sizeof(NormalMappedVertex)), indices, alphaTest, alphaRef, alphaBlend,
		static_cast<uint32_t>(toD3DBlend(srcBlend)), static_cast<uint32_t>(toD3DBlend(dstBlend)), twoSided, m_data->label};
	if (sorted && sorted->captureVertices)
	{
		capture.vertices = {reinterpret_cast<const uint8_t *>(sorted->captureVertices),
			static_cast<std::size_t>(sorted->vertexCount) * sorted->vertexStride};
		capture.stride = sorted->vertexStride;
		capture.indices = {sorted->captureIndices, static_cast<std::size_t>(sorted->polygonCount) * 3};
	}
	const bool drawn = m_data->drawResolved(device, bindings, [&](ScopedDeviceState &state) {
		if (!m_data->applyMeshState([&](D3DRENDERSTATETYPE type, DWORD value) {
			return state.setRenderState(type, value);
		}, mesh))
			return false;
		if (sorted)
			return drawSortedRange(device, *sorted);
		return SUCCEEDED(device->DrawIndexedPrimitiveUP(D3DPT_TRIANGLELIST, 0, static_cast<UINT>(vertices.size()),
			static_cast<UINT>(indices.size() / 3), indices.data(), D3DFMT_INDEX32, vertices.data(), sizeof(NormalMappedVertex)));
	}, sorted && !sorted->captureVertices ? nullptr : &capture, sorted ? sorted->vertexStride : 0);
	if (drawn)
		submitLayer(bindings.vertex, bindings.pixel);
	return drawn;
}

std::shared_ptr<const NativePass::PreparedSortedDraw> NativePass::prepareSorted(const SetBinding &setBinding,
	const std::function<void *(std::string_view)> &getTexture,
	bool alphaTest, bool alphaBlend, bool depthWrite, bool twoSided,
	BlendFactor srcBlend, BlendFactor dstBlend, uint8_t alphaRef) const
{
	auto prepared = std::make_shared<PreparedSortedDraw>();
	prepared->pass = m_data.get();
	prepared->state = {alphaTest, alphaBlend, depthWrite, twoSided, srcBlend, dstBlend, alphaRef, false};
	if (!m_data->resolve(setBinding, getTexture, prepared->bindings))
		return {};
	for (const auto &sampler : m_data->samplers)
	{
		auto *texture = prepared->bindings.textures[sampler.slot];
		texture->AddRef();
		prepared->retainedTextures[sampler.slot].reset(texture);
	}
	return prepared;
}

bool NativePass::sameSortedState(const PreparedSortedDraw &left, const PreparedSortedDraw &right)
{
	if (left.pass != right.pass || left.state != right.state || left.bindings.textures != right.bindings.textures)
		return false;
	const auto sameRange = [](const auto &a, const auto &b, RegisterRange range) {
		return !range.count || std::memcmp(a.data() + range.first, b.data() + range.first, range.count * sizeof(a[0])) == 0;
	};
	return sameRange(left.bindings.vertex.floats, right.bindings.vertex.floats, left.pass->vs.floatReads) &&
		sameRange(left.bindings.vertex.booleans, right.bindings.vertex.booleans, left.pass->vs.booleanReads) &&
		sameRange(left.bindings.pixel.floats, right.bindings.pixel.floats, left.pass->ps.floatReads);
}

bool NativePass::drawPreparedSorted(void *handle, const PreparedSortedDraw &prepared, const SortedRetailEffectRange &range)
{
	auto *device = static_cast<IDirect3DDevice9 *>(handle);
	bool submitted = false;
	prepared.pass->drawResolved(device, prepared.bindings, [&](ScopedDeviceState &state) {
		return prepared.pass->applyMeshState([&](D3DRENDERSTATETYPE type, DWORD value) {
			return state.setRenderState(type, value);
		}, prepared.state) && drawSortedRange(device, range);
	}, nullptr, range.vertexStride, &submitted);
	return submitted;
}

#else

struct NativePass::Data {};
std::optional<NativePass::WaterLayerProgram> NativePass::pcaLayerProgram() const { return std::nullopt; }

std::unique_ptr<NativePass> NativePass::makeWater(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeFullWater(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makePcaWater(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeRiverWater(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeTerrain(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeTerrainWithShadows(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeNormalMapped(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeShadowedNormalMapped(void *, const Effect &, CreateShader, bool, bool) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeNormalMappedComposite(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeDefaultMesh(void *, const Effect &, CreateShader) { return nullptr; }
std::unique_ptr<NativePass> NativePass::makeVegetation(void *, const Effect &, CreateShader) { return nullptr; }

bool NativePass::drawVegetation(void *, std::span<const VegetationVertex>, std::span<const uint16_t>,
	const SetBinding &, const std::function<void *(std::string_view)> &) { return false; }

bool NativePass::drawWater(void *, std::span<const WaterVertex>, std::span<const uint16_t>,
	const SetBinding &, const std::function<void *(std::string_view)> &, bool) { return false; }

bool NativePass::drawRiverWater(void *, std::span<const RiverWaterVertex>, std::span<const uint16_t>,
	const SetBinding &, const std::function<void *(std::string_view)> &) { return false; }

bool NativePass::drawTerrain(void *, std::span<const TerrainVertex>, std::span<const uint32_t>,
	std::span<const TerrainVertex>, std::span<const uint32_t>, const SetBinding &,
	const std::function<void *(std::string_view)> &, std::span<const TerrainVertex>,
	std::span<const uint32_t>, void *) { return false; }

bool NativePass::drawNormalMapped(void *, std::span<const NormalMappedVertex>, std::span<const uint32_t>,
	const SetBinding &, const std::function<void *(std::string_view)> &, bool, bool, bool, bool,
	BlendFactor, BlendFactor, uint8_t, bool, std::string_view, const SortedRetailEffectRange *, const LayerMeshSource *, bool) { return false; }

std::shared_ptr<const NativePass::PreparedSortedDraw> NativePass::prepareSorted(const SetBinding &,
	const std::function<void *(std::string_view)> &, bool, bool, bool, bool, BlendFactor, BlendFactor, uint8_t) const { return {}; }

bool NativePass::sameSortedState(const PreparedSortedDraw &, const PreparedSortedDraw &) { return false; }

bool NativePass::drawPreparedSorted(void *, const PreparedSortedDraw &, const SortedRetailEffectRange &) { return false; }

#endif

NativePass::NativePass(std::unique_ptr<Data> data) : m_data(std::move(data)) {}
NativePass::~NativePass() = default;

}
