#include "W3DDevice/GameClient/W3DLayerMeshDraw.h"
#include "WW3D2/ArrayMemo.h"
#include "RetailShader/PackRegisters.h"

#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/W3DLayerBuffers.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShaderLibrary.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/RenderMeshGroups.h"
#include "WW3D2/RenderSkinGeometry.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/htree.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/renderstats.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/vertmaterial.h"
#include "WW3D2/w3dbfmechunks.h"

#undef interface
#include "RetailShader/ShaderLibrary.h"
#include "WW3D2/RetailPass.h"
#include "WW3D2/retailfxstate.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <cmath>
#include <limits>
#include <string_view>
#include <thread>

namespace
{
bool Layer_Test_Logging_Enabled()
{
	static const bool enabled = std::getenv("GENERALSX_TEST_RENDER_TIME") != nullptr ||
		std::getenv("GENERALSX_TEST_COMMANDS") != nullptr ||
		std::getenv("GENERALSX_LAYER_TEST_LOG") != nullptr;
	return enabled;
}

bool Skin_Batch_Logging_Enabled()
{
	static const bool enabled = std::getenv("GENERALSX_TEST_SKIN_BATCH") != nullptr;
	return enabled;
}

bool Same_Layout(const RetailShader::UniformLayout &a, const RetailShader::UniformLayout &b)
{
	return a.floatRegisters == b.floatRegisters && a.intRegisters == b.intRegisters && a.boolRegisters == b.boolRegisters;
}

constexpr std::uint32_t Instance_Block_Bytes = RetailShader::defaultInstanceBlockRegisters * 16;

const RetailFX::Value *Effect_Parameter(const RetailFX::Effect &effect, std::string_view name)
{
	const auto parameter = std::find_if(effect.parameters.begin(), effect.parameters.end(),
		[name](const auto &item) { return item.value.name == name; });
	return parameter != effect.parameters.end() ? &parameter->value : nullptr;
}

std::optional<RetailFX::Program> Sorted_Program(const RetailFX::Effect &effect, const RetailFX::State &state, bool vertex)
{
	if (state.resourceUsage == RetailFX::ResourceUsage::Program)
		return RetailFX::readProgram(state.resource, vertex);
	if (state.resourceUsage != RetailFX::ResourceUsage::ArraySelector ||
		state.parameterReference != (vertex ? "VS_Array" : "PS_Array"))
		return {};
	const auto *array = Effect_Parameter(effect, state.parameterReference);
	const unsigned variant = vertex ? 0 : 37;
	if (!array || variant >= array->elements.size())
		return {};
	const auto object = array->elements[variant].object;
	return object && *object < effect.objects.size() ? RetailFX::readProgram(effect.objects[*object], vertex) : std::nullopt;
}

bool Sorted_Pass_Override(unsigned operation)
{
	switch (operation)
	{
	case 3: case 4: case 6: case 7: case 8: case 13:
		return true;
	default:
		return operation >= 165 && operation <= 171;
	}
}

std::optional<RetailShader::BlendFactor> Sorted_Blend(std::uint8_t value)
{
	using Source = RetailFX::BlendFactor;
	using Target = RetailShader::BlendFactor;
	switch (static_cast<Source>(value))
	{
	case Source::Zero: return Target::Zero;
	case Source::One: return Target::One;
	case Source::SrcColor: return Target::SourceColor;
	case Source::InvSrcColor: return Target::InverseSourceColor;
	case Source::SrcAlpha: return Target::SourceAlpha;
	case Source::InvSrcAlpha: return Target::InverseSourceAlpha;
	case Source::DestColor: return Target::DestinationColor;
	}
	return {};
}

void Apply_Registers(const RetailFX::Registers &input, RetailShader::Constants &output)
{
	for (unsigned i = 0; i < input.floats.size(); ++i)
		std::copy(input.floats[i].begin(), input.floats[i].end(), output.c[i]);
	for (unsigned i = 0; i < input.booleans.size(); ++i)
		output.setBool(i, input.booleans[i] != 0);
}

struct StateMapping
{
	unsigned state;
	unsigned operation;
};

unsigned Effect_Operation(std::string_view name)
{
	for (unsigned op = 0; op < RetailShader::effectStateCount; ++op)
		if (name == RetailShader::effectState(op).name)
			return op;
	return RetailShader::effectStateCount;
}

std::uint32_t Float_Bits(float value)
{
	std::uint32_t bits;
	std::memcpy(&bits, &value, sizeof(bits));
	return bits;
}

std::array<std::uint32_t, RetailShader::fixedRenderStateCount> Default_Render_States()
{
	std::array<std::uint32_t, RetailShader::fixedRenderStateCount> states{};
	states[D3DRS_ZENABLE] = D3DZB_TRUE;
	states[D3DRS_ZWRITEENABLE] = TRUE;
	states[D3DRS_ZFUNC] = D3DCMP_LESSEQUAL;
	states[D3DRS_FILLMODE] = D3DFILL_SOLID;
	states[D3DRS_SRCBLEND] = D3DBLEND_ONE;
	states[D3DRS_DESTBLEND] = D3DBLEND_ZERO;
	states[D3DRS_CULLMODE] = D3DCULL_CCW;
	states[D3DRS_ALPHAFUNC] = D3DCMP_ALWAYS;
	states[D3DRS_FOGEND] = Float_Bits(1.0f);
	states[D3DRS_FOGDENSITY] = Float_Bits(1.0f);
	states[D3DRS_STENCILFAIL] = D3DSTENCILOP_KEEP;
	states[D3DRS_STENCILZFAIL] = D3DSTENCILOP_KEEP;
	states[D3DRS_STENCILPASS] = D3DSTENCILOP_KEEP;
	states[D3DRS_STENCILFUNC] = D3DCMP_ALWAYS;
	states[D3DRS_STENCILMASK] = 0xffffffffu;
	states[D3DRS_STENCILWRITEMASK] = 0xffffffffu;
	states[D3DRS_TEXTUREFACTOR] = 0xffffffffu;
	states[D3DRS_CLIPPING] = TRUE;
	states[D3DRS_LIGHTING] = TRUE;
	states[D3DRS_COLORVERTEX] = TRUE;
	states[D3DRS_LOCALVIEWER] = TRUE;
	states[D3DRS_DIFFUSEMATERIALSOURCE] = D3DMCS_COLOR1;
	states[D3DRS_SPECULARMATERIALSOURCE] = D3DMCS_COLOR2;
	states[D3DRS_COLORWRITEENABLE] = Render::ColorWriteAll;
	states[D3DRS_BLENDOP] = D3DBLENDOP_ADD;
	return states;
}

std::array<std::uint32_t, RetailShader::fixedStageStateCount> Default_Stage_States(unsigned stage)
{
	std::array<std::uint32_t, RetailShader::fixedStageStateCount> states{};
	states[D3DTSS_COLOROP] = stage == 0 ? D3DTOP_MODULATE : D3DTOP_DISABLE;
	states[D3DTSS_ALPHAOP] = stage == 0 ? D3DTOP_SELECTARG1 : D3DTOP_DISABLE;
	states[D3DTSS_COLORARG1] = states[D3DTSS_ALPHAARG1] = D3DTA_TEXTURE;
	states[D3DTSS_COLORARG2] = states[D3DTSS_ALPHAARG2] = D3DTA_CURRENT;
	states[D3DTSS_COLORARG0] = states[D3DTSS_ALPHAARG0] = D3DTA_CURRENT;
	states[D3DTSS_RESULTARG] = D3DTA_CURRENT;
	states[D3DTSS_TEXCOORDINDEX] = stage;
	states[D3DTSS_ADDRESSU] = states[D3DTSS_ADDRESSV] = states[D3DTSS_ADDRESSW] = D3DTADDRESS_WRAP;
	states[D3DTSS_MAGFILTER] = states[D3DTSS_MINFILTER] = D3DTEXF_POINT;
	states[D3DTSS_MIPFILTER] = D3DTEXF_NONE;
	states[D3DTSS_MAXANISOTROPY] = 1;
	return states;
}

void Copy_Matrix(const Matrix4x4 &in, float (&out)[4][4])
{
	for (unsigned row = 0; row < 4; ++row)
		for (unsigned column = 0; column < 4; ++column)
			out[row][column] = in[row][column];
}

void Copy_Color(const D3DCOLORVALUE &in, float (&out)[4])
{
	out[0] = in.r;
	out[1] = in.g;
	out[2] = in.b;
	out[3] = in.a;
}

RetailShader::FixedLightState Fixed_Light(const D3DLIGHT8 &light)
{
	RetailShader::FixedLightState result;
	result.type = light.Type;
	Copy_Color(light.Diffuse, result.diffuse);
	Copy_Color(light.Specular, result.specular);
	Copy_Color(light.Ambient, result.ambient);
	result.position[0] = light.Position.x;
	result.position[1] = light.Position.y;
	result.position[2] = light.Position.z;
	result.direction[0] = light.Direction.x;
	result.direction[1] = light.Direction.y;
	result.direction[2] = light.Direction.z;
	result.range = light.Range;
	result.falloff = light.Falloff;
	result.attenuation[0] = light.Attenuation0;
	result.attenuation[1] = light.Attenuation1;
	result.attenuation[2] = light.Attenuation2;
	result.theta = light.Theta;
	result.phi = light.Phi;
	return result;
}

void Fill_Fixed_Member(const DX8MeshDraw &draw, const DX8MeshDrawObserver &tracked, RetailShader::FixedDrawState &fixed)
{
	fixed.lights.clear();
	fixed.render[D3DRS_AMBIENT] = draw.states.Value(Render::Render_State_Slot(D3DRS_AMBIENT)).value_or(0);
	Copy_Matrix(draw.insertSnapshot ? tracked.world : draw.bindings.world, fixed.world);
	Copy_Matrix(draw.insertSnapshot ? tracked.view : draw.bindings.view, fixed.view);
	Copy_Color(tracked.material.Diffuse, fixed.material[0]);
	Copy_Color(tracked.material.Ambient, fixed.material[1]);
	Copy_Color(tracked.material.Specular, fixed.material[2]);
	Copy_Color(tracked.material.Emissive, fixed.material[3]);
	fixed.materialPower = tracked.material.Power;
	for (unsigned i = 0; i < std::size(draw.bindings.Lights); ++i)
		if (draw.insertSnapshot)
		{
			if (tracked.lights[i])
				fixed.lights.push_back(Fixed_Light(*tracked.lights[i]));
		}
		else if (draw.bindings.LightEnable[i])
			fixed.lights.push_back(Fixed_Light(draw.bindings.Lights[i]));
}

void Fill_Fixed_State(const DX8MeshDraw &draw, const DX8MeshDrawObserver &tracked, RetailShader::FixedDrawState &fixed)
{
	static const auto defaults = Default_Render_States();
	fixed.render = defaults;
	for (unsigned i = 0; i < Render::SnapshotRenderStates; ++i)
		if (const auto value = draw.states.Value(Render::Render_State_Slot(i)))
			fixed.render[i] = *value;
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
	{
		fixed.stage[stage] = Default_Stage_States(stage);
		for (unsigned i = 0; i < Render::SnapshotStageStates; ++i)
			if (const auto value = draw.states.Value(Render::Stage_State_Slot(stage, i)))
				fixed.stage[stage][i] = *value;
		const auto &textureTransform = stage < draw.textureTransforms.size()
			? draw.textureTransforms[stage] : tracked.textureTransforms[stage];
		Copy_Matrix(textureTransform, fixed.texture[stage]);
	}
	Copy_Matrix(tracked.projection, fixed.projection);
	Fill_Fixed_Member(draw, tracked, fixed);
	fixed.viewport[0] = float(tracked.viewport.X);
	fixed.viewport[1] = float(tracked.viewport.Y);
	fixed.viewport[2] = float(tracked.viewport.Width);
	fixed.viewport[3] = float(tracked.viewport.Height);
}

#define STATE(name) {name, Effect_Operation(#name)}
const StateMapping &Pass_Mapping(std::size_t index)
{
	static const StateMapping mapping[] = {
		STATE(D3DRS_ZENABLE), STATE(D3DRS_ZWRITEENABLE), STATE(D3DRS_ZFUNC), STATE(D3DRS_FILLMODE),
		STATE(D3DRS_CULLMODE), STATE(D3DRS_SRCBLEND), STATE(D3DRS_DESTBLEND), STATE(D3DRS_ALPHABLENDENABLE),
		STATE(D3DRS_BLENDOP), STATE(D3DRS_COLORWRITEENABLE), STATE(D3DRS_STENCILENABLE), STATE(D3DRS_STENCILFAIL),
		STATE(D3DRS_STENCILZFAIL), STATE(D3DRS_STENCILPASS), STATE(D3DRS_STENCILFUNC), STATE(D3DRS_STENCILREF),
		STATE(D3DRS_STENCILMASK), STATE(D3DRS_STENCILWRITEMASK)
	};
	return mapping[index];
}
#undef STATE
constexpr std::size_t PassMappingCount = 18;

constexpr std::array EffectRenderStates{
	D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ZFUNC, D3DRS_FILLMODE, D3DRS_CULLMODE,
	D3DRS_SRCBLEND, D3DRS_DESTBLEND, D3DRS_ALPHABLENDENABLE, D3DRS_BLENDOP, D3DRS_COLORWRITEENABLE,
	D3DRS_STENCILENABLE, D3DRS_STENCILFAIL, D3DRS_STENCILZFAIL, D3DRS_STENCILPASS, D3DRS_STENCILFUNC,
	D3DRS_STENCILREF, D3DRS_STENCILMASK, D3DRS_STENCILWRITEMASK, D3DRS_ALPHATESTENABLE, D3DRS_ALPHAREF,
	D3DRS_ALPHAFUNC, D3DRS_ZBIAS, D3DRS_CLIPPLANEENABLE,
};

constexpr std::array EffectFogStates{D3DRS_FOGENABLE, D3DRS_FOGCOLOR, D3DRS_FOGSTART, D3DRS_FOGEND};


const std::vector<RetailShader::FixedVertexElement> *Fvf_Elements(unsigned fvf, unsigned stride, std::string &error)
{
	struct Entry
	{
		std::optional<std::vector<RetailShader::FixedVertexElement>> elements;
		std::uint32_t stride = 0;
		std::string error;
	};
	static thread_local std::map<unsigned, Entry> entries;
	auto found = entries.find(fvf);
	if (found == entries.end())
	{
		Entry entry;
		entry.elements = RetailShader::fvfElements(fvf, entry.stride, entry.error);
		found = entries.emplace(fvf, std::move(entry)).first;
	}
	const Entry &entry = found->second;
	if (!entry.elements || entry.stride != stride)
	{
		error = entry.error;
		return nullptr;
	}
	error.clear();
	return &*entry.elements;
}

std::optional<RetailShader::PassState> Decode_Pass_Uncached(const RetailShader::FixedDrawState &fixed)
{
	RetailShader::PassRecord record;
	for (std::size_t index = 0; index < PassMappingCount; ++index)
	{
		const StateMapping &entry = Pass_Mapping(index);
		if (entry.operation == RetailShader::effectStateCount)
			return std::nullopt;
		RetailShader::StateInput input;
		input.operation = entry.operation;
		if (!RetailShader::applyState(record, input, fixed.render[entry.state]))
			return std::nullopt;
	}
	return std::move(record.state);
}

std::optional<RetailShader::PassState> Decode_Pass(const RetailShader::FixedDrawState &fixed)
{
	static thread_local ArrayMemo<PassMappingCount, std::optional<RetailShader::PassState>> memo;
	ArrayMemo<PassMappingCount, std::optional<RetailShader::PassState>>::Key key;
	for (std::size_t index = 0; index < PassMappingCount; ++index)
		key[index] = fixed.render[Pass_Mapping(index).state];
	return memo.get(key, [&fixed] { return Decode_Pass_Uncached(fixed); });
}

constexpr std::size_t SamplerMappingCount = 10;

const StateMapping *Sampler_Mapping()
{
	static const StateMapping mapping[] = {
		{D3DTSS_ADDRESSU, Effect_Operation("AddressU")},
		{D3DTSS_ADDRESSV, Effect_Operation("AddressV")},
		{D3DTSS_ADDRESSW, Effect_Operation("AddressW")},
		{D3DTSS_BORDERCOLOR, Effect_Operation("BorderColor")},
		{D3DTSS_MAGFILTER, Effect_Operation("MagFilter")},
		{D3DTSS_MINFILTER, Effect_Operation("MinFilter")},
		{D3DTSS_MIPFILTER, Effect_Operation("MipFilter")},
		{D3DTSS_MIPMAPLODBIAS, Effect_Operation("MipMapLodBias")},
		{D3DTSS_MAXMIPLEVEL, Effect_Operation("MaxMipLevel")},
		{D3DTSS_MAXANISOTROPY, Effect_Operation("MaxAnisotropy")}
	};
	return mapping;
}

std::optional<Render::SamplerDesc> Decode_Sampler_Uncached(const RetailShader::FixedDrawState &fixed, unsigned stage)
{
	const StateMapping *mapping = Sampler_Mapping();
	RetailShader::PassRecord record;
	for (std::size_t index = 0; index < SamplerMappingCount; ++index)
	{
		const StateMapping &entry = mapping[index];
		if (entry.operation == RetailShader::effectStateCount)
			return std::nullopt;
		RetailShader::StateInput input;
		input.operation = entry.operation;
		if (!RetailShader::applyState(record, input, fixed.stage[stage][entry.state]))
			return std::nullopt;
	}
	std::vector<RetailPass::Issue> issues;
	const Render::SamplerDesc sampler = RetailPass::samplerFor(record.samplers.front().second, {}, &issues);
	return issues.empty() ? std::optional<Render::SamplerDesc>(sampler) : std::nullopt;
}

std::optional<Render::SamplerDesc> Decode_Sampler(const RetailShader::FixedDrawState &fixed, unsigned stage)
{
	static thread_local ArrayMemo<SamplerMappingCount, std::optional<Render::SamplerDesc>> memo;
	ArrayMemo<SamplerMappingCount, std::optional<Render::SamplerDesc>>::Key key;
	const StateMapping *mapping = Sampler_Mapping();
	for (std::size_t index = 0; index < SamplerMappingCount; ++index)
		key[index] = fixed.stage[stage][mapping[index].state];
	return memo.get(key, [&fixed, stage] { return Decode_Sampler_Uncached(fixed, stage); });
}

RetailShader::TextureKind Fixed_Texture_Kind(Render::TextureKind kind)
{
	switch (kind)
	{
	case Render::TextureKind::Cube: return RetailShader::TextureKind::Cube;
	case Render::TextureKind::Volume: return RetailShader::TextureKind::Volume;
	case Render::TextureKind::Texture2D: return RetailShader::TextureKind::Texture2D;
	}
	return RetailShader::TextureKind::Texture2D;
}

Render::UniformBinding Pack_Uniforms(Render::Device &device, const RetailShader::Interface &interface,
	const RetailShader::Constants &constants)
{
	const auto layout = RetailShader::uniformLayout(interface);
	static thread_local std::vector<std::uint8_t> bytes;
	constants.packInto(layout, bytes);
	const auto size = static_cast<std::uint32_t>(bytes.size());
	const auto allocation = device.Allocate_Transient(Render::BufferUsage::Uniform, size);
	if (!allocation)
		return {};
	std::memcpy(allocation.cpu, bytes.data(), bytes.size());
	return {allocation.buffer, allocation.offset, size};
}

template<class Buffer>
bool Read_DX8_Range(Buffer *buffer, unsigned offset, std::vector<std::uint8_t> &bytes)
{
	BYTE *data = nullptr;
	if (!buffer || FAILED(buffer->Lock(offset, static_cast<unsigned>(bytes.size()), &data, D3DLOCK_READONLY)) || !data)
		return false;
	std::memcpy(bytes.data(), data, bytes.size());
	buffer->Unlock();
	return true;
}

bool Known_State_Equals_Device(const Render::StateBlock &states)
{
	auto *device = DX8Wrapper::_Get_D3D_Device8();
	if (!device)
		return false;
	for (unsigned i = 0; i < Render::SnapshotRenderStates; ++i)
		if (const auto captured = states.Value(Render::Render_State_Slot(i)))
		{
			DWORD value = 0;
			if (SUCCEEDED(device->GetRenderState(static_cast<D3DRENDERSTATETYPE>(i), &value)) && value != *captured)
				return false;
		}
	for (unsigned stage = 0; stage < Render::SnapshotStages; ++stage)
		for (unsigned i = 1; i < Render::SnapshotStageStates; ++i)
			if (const auto captured = states.Value(Render::Stage_State_Slot(stage, i)))
			{
				DWORD value = 0;
				if (SUCCEEDED(device->GetTextureStageState(stage, static_cast<D3DTEXTURESTAGESTATETYPE>(i), &value)) && value != *captured)
					return false;
			}
	return true;
}

bool Take_Mesh_Readback(Render::Device &device, Render::ReadbackId readback, std::vector<std::uint8_t> &actual,
	std::size_t size, std::chrono::steady_clock::time_point deadline)
{
	if (!readback)
		return false;
	while (!device.Readback_Ready(readback) && std::chrono::steady_clock::now() < deadline)
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	actual.resize(size);
	return device.Take_Readback(readback, actual.data(), static_cast<unsigned>(size));
}

unsigned long long Hash_Bytes(const std::vector<std::uint8_t> &bytes)
{
	unsigned long long hash = 14695981039346656037ull;
	for (const auto byte : bytes)
		hash = (hash ^ byte) * 1099511628211ull;
	return hash;
}
}

struct W3DLayerMeshDraw::SortedProgram
{
	RetailFX::Program vertex;
	RetailFX::Program pixel;
	std::vector<RetailShader::StateInput> states;
	std::array<std::optional<RetailShader::SamplerState>, RetailShader::textureSlotCount> samplers;
	Render::VertexLayoutId layout;

	bool Load()
	{
		const auto effect = RetailFX::loadEffectFile("shaders/compiled/defaultw3d.fxo");
		if (!effect)
			return false;
		const auto technique = std::find_if(effect->techniques.begin(), effect->techniques.end(),
			[](const auto &item) { return item.name == "Default"; });
		if (technique == effect->techniques.end() || technique->passes.size() != 1)
			return false;
		for (const auto &state : technique->passes.front().states)
		{
			if (state.operation == 146 || state.operation == 147)
			{
				const bool isVertex = state.operation == 146;
				auto program = Sorted_Program(*effect, state, isVertex);
				if (!program)
					return false;
				(isVertex ? vertex : pixel) = std::move(*program);
			}
			else if (state.resourceUsage != RetailFX::ResourceUsage::Program || !Sorted_Pass_Override(state.operation))
			{
				if (state.resourceUsage || state.index || state.value.words.size() != 1)
					return false;
				RetailShader::StateInput input;
				input.operation = state.operation;
				input.words = state.value.words;
				states.push_back(std::move(input));
			}
		}
		for (const auto &binding : pixel.bindings)
		{
			if (binding.bank != 3)
				continue;
			const auto *sampler = Effect_Parameter(*effect, binding.name);
			if (!sampler || binding.count != 1 || binding.first >= samplers.size())
				return false;
			std::string error;
			auto inputs = RetailFX::stateInputs(sampler->samplerStates, error);
			if (!inputs)
				return false;
			for (auto &input : *inputs)
				input.index = binding.first;
			auto record = RetailShader::decodePass(*inputs);
			if (!record.deferred.empty() || record.samplers.size() != 1 || record.samplers.front().second.texture.empty() ||
				std::any_of(record.notes.begin(), record.notes.end(), [](const auto &note) {
					return note.disposition == RetailShader::Disposition::Unsupported;
				}))
				return false;
			samplers[binding.first] = std::move(record.samplers.front().second);
		}
		return !vertex.tokens.empty() && !pixel.tokens.empty();
	}
};

struct W3DLayerMeshDraw::EffectRecipe
{
	Render::PipelineDesc desc;
	Render::PipelineId pipeline;
	Render::PipelineId instancedPipeline;
	bool instancedTried = false;
	std::array<Render::SamplerId, Render::MaxPixelTextures> samplers{};
	std::array<bool, Render::MaxPixelTextures> sampled{};
	RetailShader::PassState state;
	RetailPass::BoundStages bound;
	std::vector<Render::VertexUsage> usages;
	RetailShader::UniformLayout vertexLayout{};
	RetailShader::UniformLayout pixelLayout{};
	RetailShader::FixedState fixed{};
	RetailFX::ParamPlan vertexPlan;
	RetailFX::ParamPlan pixelPlan;
	std::vector<unsigned> vertexSlots;
	std::vector<unsigned> pixelSlots;
	std::vector<Render::MeshRunRegisters> vertexRanges;
	std::vector<Render::MeshRunRegisters> pixelRanges;
	std::uint64_t vertexHash = 0;
	std::uint64_t pixelHash = 0;
};

std::size_t W3DLayerMeshDraw::RecipeHash::operator()(const std::vector<std::uint32_t> &key) const
{
	std::uint64_t hash = 14695981039346656037ull;
	for (const std::uint32_t word : key)
		hash = (hash ^ word) * 1099511628211ull;
	return static_cast<std::size_t>(hash);
}

W3DLayerMeshDraw::W3DLayerMeshDraw(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures,
	const W3DLayerRenderCache &cache, Render::BonePalettes &palettes, bool liveDefaultMesh, bool nativeWorld)
	: Device(device), Buffers(buffers), Textures(textures), Cache(cache), Palettes(palettes), LiveDefaultMesh(liveDefaultMesh),
	NativeWorld(nativeWorld)
{
	Render::TextureDesc white;
	white.label = "sorted effect white";
	SortedWhite = Device.Create_Texture(white);
	if (SortedWhite)
	{
		const std::uint32_t pixel = 0xffffffffu;
		Render::TextureRegion region;
		region.width = region.height = 1;
		Device.Upload_Texture(SortedWhite, region, &pixel, sizeof(pixel), sizeof(pixel));
	}
	DX8Wrapper::Set_Mesh_Draw_Observer(this);
	RetailFX::Set_Layer_Mesh_Observer(this);
}

W3DLayerMeshDraw::~W3DLayerMeshDraw()
{
	DX8Wrapper::Set_Mesh_Draw_Observer(nullptr);
	RetailFX::Set_Layer_Mesh_Observer(nullptr);
	for (auto &[key, cached] : CachedTransientBuffers)
	{
		if (cached.vertices)
			Device.Release_Buffer(cached.vertices);
		if (cached.indices)
			Device.Release_Buffer(cached.indices);
	}
	if (SortedWhite)
		Device.Release_Texture(SortedWhite);
}

void W3DLayerMeshDraw::Begin(const Render::TargetFormats &formats, unsigned frame, bool reflection)
{
	Targets = formats;
	std::size_t expiredFixed = 0;
	const std::uint64_t expiredGen = StaticGeometryLifetime::Expired_Generation();
	if (FixedSweepGeneration != expiredGen)
	{
		expiredFixed = std::erase_if(FixedStaticMeshes, [](const auto &mesh) { return mesh.first.expired(); });
		FixedSweepGeneration = expiredGen;
		if (expiredFixed > 0)
			StaticGeometryLifetime::Note_Expired();
	}
	if (expiredFixed > 0 || Groups.Size() > 2048 || MemberEffectRecipes.Size() > 4096)
	{
		Groups.Clear();
		MemberEffectRecipes.Clear();
	}
	if (expiredFixed > 0 || MemberFixedRecipes.Size() > 4096 || FixedViews.Size() > 512 || FixedStates.Size() > 512)
	{
		MemberFixedRecipes.Clear();
		FixedViews.Clear();
		FixedStates.Clear();
		CachedFixedViewVersion = 0;
		CachedFixedStateValid = false;
	}
	MemberEffectDraws = MemberEffectFallbacks = MemberFixedDraws = 0;
	Frame = frame;
	Reflection = reflection;
	Active = true;
	SkinMeshes.Begin_Frame();
	Palettes.Begin_Frame(Device.Frame_Index());
	Instances.Reset_Counters();
	InstancePair.Reset_Counters();
	Render::MeshRunLimits limits;
	const std::uint32_t supported = Device.Caps().maxInstanceUniformBytes;
	limits.instanceBindingBytes = limits.instanceRunBytes = Instance_Block_Bytes;
	if (supported < Instance_Block_Bytes)
		limits.maxInstances = 1;
	Runs.Begin_Frame(Device, limits);
}

bool W3DLayerMeshDraw::Instance_World_Active() const
{
	return Reflection ? Active && NativeWorld : Native_World_Active();
}

bool W3DLayerMeshDraw::Native_World_Active() const
{
	return Active && NativeWorld && !Reflection && (!TheWaterRenderObj || !TheWaterRenderObj->isRenderingMirror());
}

void W3DLayerMeshDraw::End(unsigned frame)
{
	const bool reportRetail = Replaces_Retail_Mesh();
	const bool reportFixed = Native_World_Active() && DX8Wrapper::Live_Fixed_Enabled();
	Flush_Mesh_Runs();
	const Render::MeshRunCounters runs = Runs.Take_Counters();
	const auto instances = Instances.Counters();
	const auto pairs = InstancePair.Counters();
	{
		RenderStats &stats = RenderStats::instance();
		RenderStats::add(stats.runDraws, runs.draws + instances.instances + pairs.instances);
		RenderStats::add(stats.runCalls, runs.runs + runs.single + instances.draws + pairs.draws);
		RenderStats::add(stats.runMerged, runs.mergedDraws + instances.instances - std::min(instances.instances, instances.draws));
	}
	if (runs.failed)
		Refusals["mesh-run-submit"] += runs.failed;
	if (Skin_Batch_Logging_Enabled())
	{
		std::fprintf(stderr,
			"TEST skin-batch frame=%u pass=%s draws=%u runs=%u merged_draws=%u single=%u pairs=%u foreign=%u rollback_errors=%u recipes=%zu recipe_misses=%u\n",
			frame, Reflection ? "reflection" : "main", runs.draws, runs.runs, runs.mergedDraws, runs.single, runs.pairs, runs.foreign,
			runs.failed, Recipes.size(), RecipeMisses);
		std::fprintf(stderr, "TEST mesh-recipes frame=%u pass=%s effect_builds=%zu effect_draws=%u effect_fallbacks=%u fixed_builds=%zu fixed_draws=%u\n",
			frame, Reflection ? "reflection" : "main", MemberEffectRecipes.Size(), MemberEffectDraws, MemberEffectFallbacks,
			MemberFixedRecipes.Size(), MemberFixedDraws);
		if (SortedInstanceMembers)
			std::fprintf(stderr, "TEST sorted-instances frame=%u pass=%s members=%u draws=%u\n",
				frame, Reflection ? "reflection" : "main", SortedInstanceMembers, SortedInstanceDraws);
		for (const auto &[key, count] : SkinFallbacks)
			std::fprintf(stderr, "TEST skin-fallback frame=%u pass=%u reason=%s count=%u\n", frame, key.first, key.second, count);
	}
	SkinFallbacks.clear();
	SortedInstanceMembers = SortedInstanceDraws = 0;
	RecipeMisses = 0;
	Active = false;
	if (Wants_Picture())
	{
		for (auto &row : AuditRows)
		{
			row.vertexReadback = Device.Read_Buffer(row.vertices, row.vertexOffset, static_cast<unsigned>(row.vertexBytes.size()));
			row.indexReadback = Device.Read_Buffer(row.indices, row.indexOffset, static_cast<unsigned>(row.indexBytes.size()));
		}
	}
	if (Layer_Test_Logging_Enabled())
	{
		const char *scope = Reflection ? "reflection" : "layer";
		std::fprintf(stderr, "TEST %s-mesh-draws frame=%u submitted=%u\n", scope, frame, Submitted);
		if (EffectSubmitted || EffectShadowFallbacks)
			std::fprintf(stderr, "TEST %s-normalmapped-draws frame=%u submitted=%u shadow_fallbacks=%u\n",
				scope, frame, EffectSubmitted, EffectShadowFallbacks);
		if (reportRetail)
			std::fprintf(stderr,
				"TEST layer-retail-mesh frame=%u immediate=%u sorted=%u immediate_fallback=%u sorted_fallback=%u\n",
				frame, DefaultMeshSubmitted, DefaultMeshSortedSubmitted, DefaultMeshFallbacks, DefaultMeshSortedFallbacks);
		if (reportFixed)
			std::fprintf(stderr, "TEST layer-live-fixed frame=%u mesh=%u sorted=%u fallback=%u\n",
				frame, FixedMeshSubmitted, FixedSortedSubmitted, FixedMeshFallbacks);
		if (SortedRanges)
			std::fprintf(stderr, "TEST %s-sorted-draws frame=%u ranges=%u triangles=%u fixed=%u effect=%u submitted_triangles=%u\n",
				scope, frame, SortedRanges, SortedTriangles, SortedFixedSubmitted, SortedEffectSubmitted, SortedTrianglesSubmitted);
		for (const auto &[reason, count] : Refusals)
			std::fprintf(stderr, "TEST %s-mesh-refusals frame=%u reason=%s count=%u\n", scope, frame, reason.c_str(), count);
	}
	Submitted = 0;
	EffectSubmitted = 0;
	EffectShadowFallbacks = 0;
	DefaultMeshSubmitted = DefaultMeshFallbacks = DefaultMeshSortedSubmitted = DefaultMeshSortedFallbacks = 0;
	FixedMeshSubmitted = FixedSortedSubmitted = FixedMeshFallbacks = 0;
	SortedRanges = SortedTriangles = SortedFixedSubmitted = SortedEffectSubmitted = SortedTrianglesSubmitted = 0;
	Refusals.clear();
}

void W3DLayerMeshDraw::Record_Audit(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride)
{
	AuditRow row;
	row.model = draw.model ? draw.model->Get_Name() : draw.effect ? "sorted-effect" : "sorted-fixed";
	row.vertices = geometry.vertices.buffer;
	row.indices = geometry.indices;
	row.vertexOffset = geometry.vertices.offset + (draw.minVertex - geometry.firstVertex) * stride;
	row.indexOffset = geometry.indexOffset + geometry.firstIndex * sizeof(std::uint16_t);
	row.vertexBytes.resize(draw.vertexCount * stride);
	row.indexBytes.resize(indexCount * sizeof(std::uint16_t));
	const auto &bindings = draw.bindings;
	const unsigned legacyFirstVertex = bindings.vba_offset + bindings.index_base_offset + draw.minVertex;
	auto *legacyVertex = static_cast<DX8VertexBufferClass *>(bindings.vertex_buffers[0])->Get_DX8_Vertex_Buffer();
	auto *legacyIndex = static_cast<DX8IndexBufferClass *>(bindings.index_buffer)->Get_DX8_Index_Buffer();
	if (!Read_DX8_Range(legacyVertex, legacyFirstVertex * stride, row.vertexBytes) ||
		!Read_DX8_Range(legacyIndex, draw.firstIndex * sizeof(std::uint16_t), row.indexBytes))
	{
		++AuditLockFailures;
		return;
	}
	for (unsigned i = 0; i < indexCount; ++i)
	{
		auto *bytes = row.indexBytes.data() + i * sizeof(std::uint16_t);
		std::uint16_t word;
		std::memcpy(&word, bytes, sizeof(word));
		word = static_cast<std::uint16_t>(word - geometry.firstVertex);
		std::memcpy(bytes, &word, sizeof(word));
	}
	row.stateEqual = Known_State_Equals_Device(draw.states);
	if (draw.effect)
	{
		D3DXMATRIX legacyProjection;
		const bool fogEqual = std::memcmp(draw.effect->trackedFog, draw.effect->fog, sizeof(draw.effect->fog)) == 0;
		const bool projectionEqual = SUCCEEDED(DX8Wrapper::_Get_D3D_Device8()->GetTransform(D3DTS_PROJECTION, &legacyProjection)) &&
			std::memcmp(&projection[0][0], &legacyProjection, sizeof(legacyProjection)) == 0;
		if (!row.stateEqual || !fogEqual || !projectionEqual)
			std::fprintf(stderr,
				"TEST layer-sorted-effect-state frame=%u row=%zu known_equal=%d fog_equal=%d projection_equal=%d fog_end_legacy=%g fog_end_layer=%g\n",
				Frame, AuditRows.size(), row.stateEqual, fogEqual, projectionEqual, draw.effect->fog[3][0], draw.effect->trackedFog[3][0]);
		row.stateEqual = row.stateEqual && fogEqual && projectionEqual;
	}
	if (draw.insertSnapshot)
	{
		const auto *insert = DX8Wrapper::Find_Sort_Insert(*draw.insertSnapshot);
		std::fprintf(stderr, "TEST layer-sort-range frame=%u row=%zu effect=%d index_first=%u index_count=%u vertex_first=%u vertex_count=%u insert=%016llx flush=%016llx\n",
			Frame, AuditRows.size(), draw.effect != nullptr, draw.firstIndex, indexCount, draw.minVertex, draw.vertexCount,
			static_cast<unsigned long long>(insert ? Render::Block_Hash(*insert) : 0),
			static_cast<unsigned long long>(Render::Block_Hash(draw.states)));
		if (insert && *insert != draw.states)
			for (unsigned slot = 0; slot < Render::SnapshotSlots; ++slot)
			{
				const auto before = insert->Value(slot);
				const auto after = draw.states.Value(slot);
				if (before != after)
					std::fprintf(stderr, "TEST layer-sort-state frame=%u row=%zu slot=%u insert_known=%d insert=%08x flush_known=%d flush=%08x\n",
						Frame, AuditRows.size(), slot, before.has_value(), before.value_or(0), after.has_value(), after.value_or(0));
			}
	}
	AuditRows.push_back(std::move(row));
}

void W3DLayerMeshDraw::Check_Readbacks()
{
	if (!Audit || Frame != AuditFrame || (AuditRows.empty() && !AuditLockFailures))
		return;
	unsigned mismatched = 0;
	unsigned readbackFailed = 0;
	std::vector<std::uint8_t> vertices;
	std::vector<std::uint8_t> indices;
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
	for (std::size_t i = 0; i < AuditRows.size(); ++i)
	{
		const auto &row = AuditRows[i];
		const bool vertexRead = Take_Mesh_Readback(Device, row.vertexReadback, vertices, row.vertexBytes.size(), deadline);
		const bool indexRead = Take_Mesh_Readback(Device, row.indexReadback, indices, row.indexBytes.size(), deadline);
		const bool equal = vertexRead && indexRead && vertices == row.vertexBytes && indices == row.indexBytes && row.stateEqual;
		readbackFailed += !vertexRead || !indexRead;
		mismatched += !equal;
		std::fprintf(stderr,
			"TEST layer-mesh-row frame=%u row=%zu model=%s state_equal=%d vertex_legacy=%016llx vertex_layer=%016llx index_legacy=%016llx index_layer=%016llx\n",
			Frame, i, row.model.c_str(), row.stateEqual, Hash_Bytes(row.vertexBytes), vertexRead ? Hash_Bytes(vertices) : 0,
			Hash_Bytes(row.indexBytes), indexRead ? Hash_Bytes(indices) : 0);
	}
	std::fprintf(stderr, "TEST layer-mesh-audit frame=%u rows=%zu mismatched=%u lock_failed=%u readback_failed=%u\n",
		Frame, AuditRows.size(), mismatched, AuditLockFailures, readbackFailed);
	AuditRows.clear();
	AuditLockFailures = 0;
}

bool W3DLayerMeshDraw::Refuse(const char *reason, const std::string &detail)
{
	auto &count = Refusals[reason];
	if (count++ == 0 && !detail.empty())
		std::fprintf(stderr, "TEST %s-mesh-refusal-detail reason=%s detail=%s\n",
			Reflection ? "reflection" : "layer", reason, detail.c_str());
	return false;
}

std::optional<W3DLayerMeshDraw::Geometry> W3DLayerMeshDraw::Resolve_Geometry(const DX8MeshDraw &draw,
	unsigned indexCount, unsigned stride)
{
	if (!draw.transientVertices.empty())
	{
		const auto vertices = draw.transientVertices;
		const auto indices = draw.transientIndices;
		if (indices.empty() || vertices.size() / stride != draw.vertexCount || vertices.size() % stride != 0 ||
			vertices.size() > std::numeric_limits<std::uint32_t>::max() || indices.size() != indexCount ||
			indices.size_bytes() > std::numeric_limits<std::uint32_t>::max())
			return std::nullopt;
		if (draw.transientCacheKey && draw.transientCacheRevision)
		{
			auto &cached = CachedTransientBuffers[draw.transientCacheKey];
			if (cached.revision == draw.transientCacheRevision && cached.vertices && cached.indices &&
				cached.vertexCount == draw.vertexCount && cached.indexCount == indexCount)
				return Geometry{{cached.vertices, 0}, cached.indices, 0, 0, 0};
			if (*std::max_element(indices.begin(), indices.end()) >= draw.vertexCount)
				return std::nullopt;
			const auto vbBytes = static_cast<std::uint32_t>(vertices.size());
			const auto ibBytes = static_cast<std::uint32_t>(indices.size_bytes());
			if (!cached.vertices || cached.vertexCapacity < vbBytes)
			{
				if (cached.vertices)
					Device.Release_Buffer(cached.vertices);
				Render::BufferDesc desc;
				desc.usage = Render::BufferUsage::Vertex;
				desc.bytes = vbBytes;
				desc.initialData = vertices.data();
				desc.label = "cached transient vertices";
				cached.vertices = Device.Create_Buffer(desc);
				cached.vertexCapacity = cached.vertices ? vbBytes : 0;
			}
			else
				Device.Update_Buffer(cached.vertices, 0, vertices.data(), vbBytes);
			if (!cached.indices || cached.indexCapacity < ibBytes)
			{
				if (cached.indices)
					Device.Release_Buffer(cached.indices);
				Render::BufferDesc desc;
				desc.usage = Render::BufferUsage::Index;
				desc.bytes = ibBytes;
				desc.initialData = indices.data();
				desc.label = "cached transient indices";
				cached.indices = Device.Create_Buffer(desc);
				cached.indexCapacity = cached.indices ? ibBytes : 0;
			}
			else
				Device.Update_Buffer(cached.indices, 0, indices.data(), ibBytes);
			if (!cached.vertices || !cached.indices)
			{
				cached.revision = 0;
				return std::nullopt;
			}
			cached.vertexCount = draw.vertexCount;
			cached.indexCount = indexCount;
			cached.revision = draw.transientCacheRevision;
			return Geometry{{cached.vertices, 0}, cached.indices, 0, 0, 0};
		}
		if (*std::max_element(indices.begin(), indices.end()) >= draw.vertexCount)
			return std::nullopt;
		const auto vb = Device.Allocate_Transient(Render::BufferUsage::Vertex, static_cast<std::uint32_t>(vertices.size()));
		const auto ib = Device.Allocate_Transient(Render::BufferUsage::Index, static_cast<std::uint32_t>(indices.size_bytes()));
		if (!vb || !ib)
			return std::nullopt;
		std::memcpy(vb.cpu, vertices.data(), vertices.size());
		std::memcpy(ib.cpu, indices.data(), indices.size_bytes());
		return Geometry{{vb.buffer, vb.offset}, ib.buffer, ib.offset, 0, 0};
	}
	const auto &bindings = draw.bindings;
	const unsigned vertexBase = bindings.index_base_offset;
	const unsigned vertexEnd = vertexBase + draw.minVertex + draw.vertexCount;
	auto *vertex = bindings.vertex_buffers[0];
	auto *index = bindings.index_buffer;
	if (!vertex || !index)
		return std::nullopt;

	const auto dynamicVertex = [&]() -> Render::VertexBufferBinding {
		const auto *span = Buffers.Find_Dynamic_Vertex_Write(vertex, bindings.vba_offset);
		if (!span || !span->allocation || vertexEnd > span->bytes / stride)
			return {};
		return {span->allocation.buffer, span->allocation.offset + vertexBase * stride};
	};
	if (const auto *twin = draw.model ? Buffers.Find_Mesh(*draw.model) : nullptr; twin && twin->indices)
	{
		const auto &registration = twin->registration;
		if (draw.firstIndex < registration.firstIndex)
			return std::nullopt;
		const unsigned firstIndex = draw.firstIndex - registration.firstIndex;
		const unsigned firstVertex = twin->vertices ? registration.firstVertex : 0;
		if (firstIndex > registration.indexCount || indexCount > registration.indexCount - firstIndex ||
			draw.minVertex < firstVertex ||
			draw.minVertex - firstVertex + draw.vertexCount > static_cast<unsigned>(draw.model->Get_Vertex_Count()))
			return std::nullopt;
		const auto vertices = twin->vertices ? Render::VertexBufferBinding{twin->vertices, 0} : dynamicVertex();
		if (!vertices.buffer)
			return std::nullopt;
		return Geometry{vertices, twin->indices, 0, firstIndex, firstVertex};
	}

	const auto existing = [&](const void *key, unsigned begin, unsigned end) -> Render::BufferId {
		const auto *twin = Buffers.Find(key);
		if (!twin)
			return {};
		const auto next = twin->written.upper_bound(begin);
		if (next == twin->written.begin() || std::prev(next)->second < end)
			return {};
		return twin->id ? twin->id : Buffers.Bind(key);
	};
	Render::VertexBufferBinding vertices;
	if (bindings.vertex_buffer_types[0] == BUFFER_TYPE_DYNAMIC_DX8)
		vertices = dynamicVertex();
	else if (bindings.vertex_buffer_types[0] == BUFFER_TYPE_DX8)
	{
		const auto *resource = static_cast<DX8VertexBufferClass *>(vertex)->Get_DX8_Vertex_Buffer();
		const unsigned base = bindings.vba_offset + vertexBase;
		vertices = {existing(resource, (base + draw.minVertex) * stride, (bindings.vba_offset + vertexEnd) * stride),
			base * stride};
	}
	if (!vertices.buffer)
		return std::nullopt;
	if (bindings.index_buffer_type == BUFFER_TYPE_DYNAMIC_DX8 && draw.firstIndex >= bindings.iba_offset)
	{
		const auto *span = Buffers.Find_Dynamic_Index_Write(index, bindings.iba_offset);
		const unsigned firstIndex = draw.firstIndex - bindings.iba_offset;
		if (span && span->allocation && firstIndex + indexCount <= span->bytes / sizeof(std::uint16_t))
			return Geometry{vertices, span->allocation.buffer, span->allocation.offset, firstIndex, 0};
	}
	else if (bindings.index_buffer_type == BUFFER_TYPE_DX8)
	{
		const auto *resource = static_cast<DX8IndexBufferClass *>(index)->Get_DX8_Index_Buffer();
		const auto mirror = existing(resource, draw.firstIndex * sizeof(std::uint16_t),
			(draw.firstIndex + indexCount) * sizeof(std::uint16_t));
		if (mirror)
			return Geometry{vertices, mirror, 0, draw.firstIndex, 0};
	}
	return std::nullopt;
}

Render::ShaderId W3DLayerMeshDraw::Shader(Render::ShaderStage stage, std::uint64_t key,
	const RetailShader::CacheEntry &source, std::string &error)
{
	auto [found, inserted] = Shaders.try_emplace({stage, key});
	if (inserted)
		found->second = Cache.Shader(stage, key, source, stage == Render::ShaderStage::Vertex ? "mesh vertex" : "mesh pixel",
			&error);
	return found->second;
}

void W3DLayerMeshDraw::Ensure_Sorted_Program_Loaded()
{
	if (!SortProgramLoaded)
	{
		SortProgramLoaded = true;
		auto program = std::make_unique<SortedProgram>();
		if (program->Load())
			SortProgram = std::move(program);
	}
}

void W3DLayerMeshDraw::Prewarm_Effect_Mesh(const std::shared_ptr<const Render::SkinGeometry> &skin,
	const std::shared_ptr<const void> &rigid, std::span<const std::byte> vertices,
	std::span<const std::uint32_t> indices)
{
	if (vertices.empty() || indices.empty())
		return;
	if (skin)
		(void)SkinMeshes.Find_Detailed(skin, vertices, indices);
	else if (rigid)
		(void)SkinMeshes.Find_Rigid(rigid, vertices, indices);
}

void W3DLayerMeshDraw::Prewarm_Fixed_Mesh(MeshModelClass &model)
{
	if (model.Get_Vertex_Count() <= 0 || model.Get_Polygon_Count() <= 0)
		return;
	(void)Fixed_Static_Mesh(model, model.Get_Flag(MeshGeometryClass::SKIN) != 0, false);
}

bool W3DLayerMeshDraw::Draw_Sorted_Effect(const DX8MeshDraw &draw, const Geometry &geometry,
	unsigned indexCount, unsigned stride)
{
	Ensure_Sorted_Program_Loaded();
	if (!SortProgram || !draw.effectState || !draw.effectState->material || !TheTerrainRenderObject)
		return Refuse("sorted-effect-pass");
	auto *shroud = TheTerrainRenderObject->getShroud();
	if (!shroud || shroud->getTextureWidth() <= 0 || shroud->getTextureHeight() <= 0 ||
		shroud->getCellWidth() <= 0 || shroud->getCellHeight() <= 0)
		return Refuse("sorted-effect-shroud");

	auto &program = *SortProgram;
	const auto &effect = *draw.effect;
	const auto &bindings = *draw.effectState;
	RetailShader::FixedDrawState fixed;
	Fill_Fixed_State(draw, *this, fixed);
	auto inherited = Decode_Pass(fixed);
	if (!inherited)
		return Refuse("sorted-effect-state");
	RetailShader::PassRecord pass;
	pass.state = std::move(*inherited);
	for (const auto &input : program.states)
		if (!RetailShader::applyState(pass, input, input.words.front()))
			return Refuse("sorted-effect-state", RetailShader::effectState(input.operation).name);
	auto &state = pass.state;
	state.alphaTest = effect.alphaTest;
	if (effect.alphaTest)
	{
		state.alphaReference = effect.alphaRef;
		state.alphaCompare = RetailShader::Compare::GreaterEqual;
	}
	state.blend = effect.alphaBlend;
	if (effect.alphaBlend)
	{
		state.colorOperation = RetailShader::BlendOperation::Add;
		state.separateAlpha = false;
		state.sourceColor = Sorted_Blend(effect.srcBlend);
		state.destinationColor = Sorted_Blend(effect.dstBlend);
		if (!state.sourceColor || !state.destinationColor)
			return Refuse("sorted-effect-blend");
	}
	state.depthWrite = effect.depthWrite;
	state.cull = effect.twoSided ? RetailShader::CullMode::None : RetailShader::CullMode::Front;
	state.fog = false;

	const auto source = [](TextureBaseClass *texture) {
		return texture && !texture->Is_Missing_Texture() ? texture->Peek_D3D_Base_Texture() : nullptr;
	};
	const auto *baseTexture = source(bindings.Textures[0]);
	const auto *shroudTexture = source(shroud->getShroudTexture());
	const auto *cloudTexture = source(TheTerrainRenderObject->peekCloudTexture());
	std::array<Render::TextureBinding, RetailShader::textureSlotCount> textures{};
	RetailPass::BoundStages stages;
	for (unsigned slot = 0; slot < textures.size(); ++slot)
	{
		const auto &sampler = program.samplers[slot];
		if (!sampler)
			continue;
		const auto &name = sampler->texture;
		const auto *texture = name == "DiffuseTexture" || name == "Texture_0" ? baseTexture :
			name == "ShroudTexture" ? shroudTexture : name == "CloudTexture" ? cloudTexture : nullptr;
		auto id = texture ? Textures.Bind(texture) : name == "CloudTexture" ? SortedWhite : Render::TextureId{};
		if (!id)
			return Refuse("sorted-effect-texture-source", name);
		std::vector<RetailPass::Issue> issues;
		const auto defaults = RetailPass::worldSamplerDefaults(
			draw.states.Value(Render::Stage_State_Slot(slot, D3DTSS_MAXANISOTROPY)).value_or(1));
		textures[slot] = {id, Device.Create_Sampler(RetailPass::samplerFor(*sampler, defaults, &issues))};
		if (!textures[slot].sampler || !issues.empty())
			return Refuse("sorted-effect-sampler", name);
		stages.kinds[slot] = Render::TextureKind::Texture2D;
	}
	const auto options = RetailPass::optionsFor(state, stages, true);
	std::string error;
	auto *library = W3DShaderLibrary::Get();
	const auto *vertex = library ? library->shaderFor(program.vertex.tokens, program.vertex.hashes, {}, error) : nullptr;
	const auto *pixel = vertex ? library->shaderFor(program.pixel.tokens, program.pixel.hashes, options, error) : nullptr;
	if (!vertex || !pixel)
		return Refuse("sorted-effect-shader", error);
	if (!program.layout)
	{
		std::vector<Render::ShaderInput> inputs;
		for (const auto &input : vertex->translation.shaderInterface.inputs)
		{
			Render::VertexUsage usage;
			if (!Render::Usage_From_D3D(input.usage, usage))
				return Refuse("sorted-effect-layout");
			inputs.push_back({input.location, usage, input.usageIndex});
		}
		Render::VertexLayoutDesc desc;
		const unsigned fvf = draw.bindings.vertex_buffers[0]->FVF_Info().Get_FVF();
		if (!Render::Effect_Layout(Render::Elements_From_Fvf(fvf), inputs, desc))
			return Refuse("sorted-effect-layout");
		program.layout = Cache.Layout(desc);
	}
	if (!program.layout || !viewport.Width || !viewport.Height)
		return Refuse("sorted-effect-layout-or-viewport");

	Render::PipelineDesc base;
	base.vertexShader = Shader(Render::ShaderStage::Vertex, program.vertex.hashes.bytecode, *vertex, error);
	base.pixelShader = Shader(Render::ShaderStage::Pixel, program.pixel.hashes.bytecode, *pixel, error);
	if (!base.vertexShader || !base.pixelShader)
		return Refuse("sorted-effect-shader", error);
	base.vertexLayout = program.layout;
	base.targets = Targets;
	base.label = "sorted effect";
	std::vector<RetailPass::Issue> issues;
	const auto desc = RetailPass::worldPipelineFor(state, base, &issues);
	if (!issues.empty())
		return Refuse("sorted-effect-pipeline-state", issues.front().reason);
	const auto pipeline = Cache.Pipeline(desc, &error);
	if (!pipeline)
		return Refuse("sorted-effect-pipeline", error);

	D3DXMATRIX viewMatrix, projectionMatrix, inverseView;
	std::memcpy(&viewMatrix, &bindings.view[0][0], sizeof(viewMatrix));
	std::memcpy(&projectionMatrix, &projection[0][0], sizeof(projectionMatrix));
	if (!D3DXMatrixInverse(&inverseView, nullptr, &viewMatrix))
		return Refuse("sorted-effect-view");
	const auto worldMatrix = bindings.world.Transpose();
	const float scaleU = 1.0f / (shroud->getCellWidth() * static_cast<float>(shroud->getTextureWidth()));
	const float scaleV = 1.0f / (shroud->getCellHeight() * static_cast<float>(shroud->getTextureHeight()));
	const RetailFX::Register shroudUV{scaleU, scaleV,
		(shroud->getCellWidth() - shroud->getDrawOriginX()) * scaleU,
		(shroud->getCellHeight() - shroud->getDrawOriginY()) * scaleV};
	const auto setBinding = [&](const RetailFX::Binding &binding, std::span<RetailFX::Register> values, std::span<int>) {
		if (values.empty())
			return;
		const auto copy = [&](const auto &data) {
			for (std::size_t i = 0; i < std::min(values.size(), std::size(data)); ++i)
				std::copy_n(data[i], 4, values[i].begin());
		};
		const auto color = [&](auto get) {
			Vector3 value;
			(bindings.material->*get)(&value);
			values[0] = {value.X, value.Y, value.Z, 0.0f};
		};
		const auto &name = binding.name;
		if (name == "World")
			for (std::size_t i = 0; i < std::min(values.size(), std::size_t{4}); ++i)
				values[i] = {worldMatrix[i][0], worldMatrix[i][1], worldMatrix[i][2], worldMatrix[i][3]};
		else if (name == "View") RetailFX::writeMatrix(values, viewMatrix);
		else if (name == "Projection") RetailFX::writeMatrix(values, projectionMatrix);
		else if (name == "ViewI") RetailFX::writeMatrix(values, inverseView);
		else if (name == "Shroud") values[0] = shroudUV;
		else if (name == "Fog") copy(effect.trackedFog);
		else if (name == "DirectionalLight") copy(effect.directional);
		else if (name == "PointLight") copy(effect.point);
		else if (name == "AmbientLightColor") std::copy_n(effect.ambientLight, 4, values[0].begin());
		else if (name == "DiffuseColor") values[0] = {1, 1, 1, 1};
		else if (name == "ColorAmbient") color(&VertexMaterialClass::Get_Ambient);
		else if (name == "ColorDiffuse") color(&VertexMaterialClass::Get_Diffuse);
		else if (name == "ColorSpecular") color(&VertexMaterialClass::Get_Specular);
		else if (name == "ColorEmissive") color(&VertexMaterialClass::Get_Emissive);
		else if (name == "Shininess") values[0][0] = bindings.material->Get_Shininess();
		else if (name == "Opacity") values[0][0] = effect.vertexOpacity;
		else if (name == "OpacityOverride") values[0][0] = effect.overrideOpacity;
		else if (name == "HouseColorEnable") values[0][0] = 0.0f;
		else if (name == "Cloud") values[0] = W3DShaderManager::getRetailCloudUV();
	};
	RetailFX::Registers vertexRegisters, pixelRegisters;
	if (!RetailFX::fillRegisters(program.vertex, setBinding, vertexRegisters) ||
		!RetailFX::fillRegisters(program.pixel, setBinding, pixelRegisters))
		return Refuse("sorted-effect-registers");
	RetailShader::Constants vs, ps;
	Apply_Registers(vertexRegisters, vs);
	Apply_Registers(pixelRegisters, ps);
	RetailPass::fixedUniformsFor(state, ps.fixed);
	const auto vertexUniforms = Pack_Uniforms(Device, vertex->translation.shaderInterface, vs);
	const auto pixelUniforms = Pack_Uniforms(Device, pixel->translation.shaderInterface, ps);
	if (!vertexUniforms.buffer || !pixelUniforms.buffer)
		return Refuse("sorted-effect-uniforms");
	if (!Device.Set_Textures(Render::ShaderStage::Pixel, 0, textures.data(), static_cast<unsigned>(textures.size())))
		return Refuse("sorted-effect-texture-binding");

	return Submit(draw, geometry, indexCount, stride, pipeline, vertexUniforms, pixelUniforms, state.stencilReference.value_or(0));
}

bool W3DLayerMeshDraw::Effect_Shadow_Ready(const void *texture)
{
	if (Textures.Find_External(texture))
		return true;
	++EffectShadowFallbacks;
	return false;
}

void W3DLayerMeshDraw::Retail_Mesh_Result(unsigned submitted, unsigned fallback, bool sorted)
{
	if (sorted)
		DefaultMeshSortedSubmitted += submitted;
	else
	{
		DefaultMeshSubmitted += submitted;
		DefaultMeshFallbacks += fallback;
	}
}

void W3DLayerMeshDraw::Sorted_Default_Mesh_Result(bool submitted)
{
	++(submitted ? DefaultMeshSortedSubmitted : DefaultMeshSortedFallbacks);
}

void W3DLayerMeshDraw::Live_Fixed_Mesh_Result(bool sorted, bool submitted)
{
	if (submitted)
		++(sorted ? FixedSortedSubmitted : FixedMeshSubmitted);
	else
		++FixedMeshFallbacks;
}

void W3DLayerMeshDraw::Begin_Effect_Batch()
{
	EffectBatch.clear();
	Pair.clear();
	InstancePair.Clear();
	PreparingEffectBatch = true;
}

bool W3DLayerMeshDraw::End_Effect_Batch(bool prepared)
{
	PreparingEffectBatch = false;
	if (prepared)
	{
		Flush_Instances();
		prepared = InstancePair.Flush(Device, Palettes.Binding());
	}
	InstancePair.Clear();
	if (prepared && !Pair.empty())
		prepared = Submit_Pair();
	Pair.clear();
	if (prepared)
		for (auto &effect : EffectBatch)
			if (!Submit_Effect(effect))
			{
				prepared = false;
				break;
			}
	EffectBatch.clear();
	return prepared;
}

void W3DLayerMeshDraw::Flush_Instances()
{
	if (!Instances.Flush(Device, Palettes.Binding()))
		Refuse("skin-instance-submit");
}

void W3DLayerMeshDraw::Skin_Fallback(unsigned pass, const char *reason)
{
	if (Skin_Batch_Logging_Enabled())
		++SkinFallbacks[{pass, reason}];
}

void W3DLayerMeshDraw::Flush_Mesh_Runs()
{
	Runs.Flush();
	Flush_Instances();
}

bool W3DLayerMeshDraw::Draw_Sorted_Instances(std::span<const Render::InstanceDraw> draws)
{
	Flush_Mesh_Runs();
	for (const auto &draw : draws)
	{
		if (!Instances.Append(draw))
		{
			Instances.Clear();
			return Refuse("sorted-instance-record");
		}
	}
	const auto drawsBefore = Instances.Counters().draws;
	const bool submitted = Instances.Flush(Device, Palettes.Binding());
	SortedInstanceMembers += static_cast<unsigned>(draws.size());
	SortedInstanceDraws += Instances.Counters().draws - drawsBefore;
	return submitted || Refuse("sorted-instance-submit");
}

Render::ScissorRect W3DLayerMeshDraw::Sorted_Coverage(const Render::InstanceDraw &draw, const SphereClass &bounds) const
{
	const auto &area = draw.state.viewport;
	const Render::ScissorRect full{static_cast<std::int32_t>(area.x), static_cast<std::int32_t>(area.y),
		static_cast<std::uint32_t>(area.width), static_cast<std::uint32_t>(area.height)};
	Vector3 minimum, maximum;
	if (draw.palette)
	{
		const auto *skin = draw.mesh->geometry;
		const auto rows = Palettes.Rows();
		if (!skin || skin->bounds.empty() || *draw.palette >= rows.size() || draw.mesh->highestBone >= rows.size() - *draw.palette)
			return full;
		const float limit = std::numeric_limits<float>::max();
		minimum.Set(limit, limit, limit);
		maximum.Set(-limit, -limit, -limit);
		for (const auto &box : skin->bounds)
		{
			const auto &bone = rows[*draw.palette + box.bone];
			for (unsigned axis = 0; axis < 3; ++axis)
			{
				float low = bone[axis * 4 + 3];
				float high = low;
				for (unsigned part = 0; part < 3; ++part)
				{
					const float a = bone[axis * 4 + part] * box.minimum[part];
					const float b = bone[axis * 4 + part] * box.maximum[part];
					low += std::min(a, b);
					high += std::max(a, b);
				}
				if (!std::isfinite(low) || !std::isfinite(high))
					return full;
				minimum[axis] = std::min(minimum[axis], low);
				maximum[axis] = std::max(maximum[axis], high);
			}
		}
	}
	else
	{
		if (!bounds.Is_Valid())
			return full;
		const Vector3 radius(bounds.Radius, bounds.Radius, bounds.Radius);
		minimum = bounds.Center - radius;
		maximum = bounds.Center + radius;
	}

	const auto worldToView = view.Transpose();
	const auto viewToClip = projection.Transpose();
	float left = 1.0f, top = 1.0f, right = -1.0f, bottom = -1.0f;
	for (unsigned corner = 0; corner < 8; ++corner)
	{
		const Vector3 point(corner & 1 ? maximum.X : minimum.X, corner & 2 ? maximum.Y : minimum.Y,
			corner & 4 ? maximum.Z : minimum.Z);
		Vector4 eye, clip;
		Matrix4x4::Transform_Vector(worldToView, point, &eye);
		Matrix4x4::Transform_Vector(viewToClip, eye, &clip);
		if (clip.W <= 0.0f || !std::isfinite(clip.W))
			return full;
		const float x = clip.X / clip.W;
		const float y = -clip.Y / clip.W;
		if (!std::isfinite(x) || !std::isfinite(y))
			return full;
		left = std::min(left, x);
		right = std::max(right, x);
		top = std::min(top, y);
		bottom = std::max(bottom, y);
	}
	const auto pixel = [](float edge, float size) { return (std::clamp(edge, -1.0f, 1.0f) + 1.0f) * size * 0.5f; };
	const auto l = static_cast<std::int32_t>(std::max(0.0f, std::floor(pixel(left, area.width)) - 1.0f));
	const auto t = static_cast<std::int32_t>(std::max(0.0f, std::floor(pixel(top, area.height)) - 1.0f));
	const auto r = static_cast<std::int32_t>(std::min(area.width, std::ceil(pixel(right, area.width)) + 1.0f));
	const auto b = static_cast<std::int32_t>(std::min(area.height, std::ceil(pixel(bottom, area.height)) + 1.0f));
	return {full.x + l, full.y + t, static_cast<std::uint32_t>(r - l), static_cast<std::uint32_t>(b - t)};
}

std::span<RetailFX::NormalMappedVertex> W3DLayerMeshDraw::Effect_Vertex_Target(std::size_t count)
{
	if (!Active || !Replaces_Retail_Mesh() || PreparingEffectBatch || Wants_Picture())
		return {};
	const auto bytes = Runs.Vertex_Target(static_cast<std::uint32_t>(count), sizeof(RetailFX::NormalMappedVertex));
	return {reinterpret_cast<RetailFX::NormalMappedVertex *>(bytes.data()), bytes.size() / sizeof(RetailFX::NormalMappedVertex)};
}

bool W3DLayerMeshDraw::Submit_Pair()
{
	if (Pair.size() != 2)
		return false;
	for (PairDraw &draw : Pair)
	{
		draw.run.vertexUniforms = draw.vertexUniforms;
		draw.run.pixelUniforms = draw.pixelUniforms;
		draw.run.vertexInstance = draw.vertexInstance;
		draw.run.pixelInstance = draw.pixelInstance;
	}
	PairDraw &shadowed = Pair[0];
	PairDraw &composite = Pair[1];
	const auto append = [&](const PairDraw &draw) {
		if (draw.held)
			return Runs.Submit(draw.run, {draw.geometry.vertices, draw.geometry.indices, draw.geometry.indexOffset});
		const auto target = Runs.Vertex_Target(static_cast<std::uint32_t>(draw.vertices.size()),
			sizeof(RetailFX::NormalMappedVertex));
		if (target.empty())
			return false;
		std::memcpy(target.data(), draw.vertices.data(), draw.vertices.size_bytes());
		return true;
	};
	const bool together = !shadowed.held && !composite.held && shadowed.vertices.data() == composite.vertices.data() &&
		shadowed.vertices.size() == composite.vertices.size() && shadowed.run.indices.data() == composite.run.indices.data() &&
		shadowed.run.indices.size() == composite.run.indices.size();
	bool submitted;
	if (together)
		submitted = append(shadowed) && Runs.Append_Pair(shadowed.run, composite.run,
			Render::Pair_Order_Safe(shadowed.recipe->desc, composite.recipe->desc,
				shadowed.recipe->fixed.alphaTest[0] != 0.0f || composite.recipe->fixed.alphaTest[0] != 0.0f));
	else
		submitted = append(shadowed) && (shadowed.held || Runs.Append(shadowed.run)) && append(composite) &&
			(composite.held || Runs.Append(composite.run));
	if (!submitted)
		return Refuse("retail-mesh-submit");
	for (const PairDraw &draw : Pair)
	{
		++Submitted;
		if (!draw.defaultMesh)
			++EffectSubmitted;
	}
	return true;
}

W3DLayerMeshDraw::EffectRecipe *W3DLayerMeshDraw::Effect_Recipe(const RetailFX::LayerMeshDraw &draw,
	const RetailShader::FixedDrawState &fixed, const std::array<Render::TextureId, Render::MaxPixelTextures> &textures,
	unsigned maxAnisotropy)
{
	const auto vertexHash = draw.vertex.hashes.bytecode;
	const auto pixelHash = draw.pixel.hashes.bytecode;
	RecipeKey.clear();
	const auto add = [&](std::uint64_t value) {
		RecipeKey.push_back(static_cast<std::uint32_t>(value));
		RecipeKey.push_back(static_cast<std::uint32_t>(value >> 32));
	};
	add(vertexHash);
	add(pixelHash);
	RecipeKey.push_back(draw.defaultMesh);
	RecipeKey.push_back(draw.source.instances ? (draw.source.instances->tree ? 1 : 2) : 0);
	RecipeKey.push_back(Targets.colorCount);
	for (unsigned i = 0; i < Targets.colorCount; ++i)
		RecipeKey.push_back(static_cast<std::uint32_t>(Targets.color[i]));
	RecipeKey.push_back(static_cast<std::uint32_t>(Targets.depth));
	RecipeKey.push_back(Targets.samples);
	for (const unsigned state : EffectRenderStates)
		RecipeKey.push_back(fixed.render[state]);
	RecipeKey.push_back(maxAnisotropy);
	for (const auto &sampler : draw.samplers)
	{
		if (sampler.slot >= textures.size())
		{
			Refuse("normalmapped-sampler-slot");
			return nullptr;
		}
		RecipeKey.push_back(sampler.slot);
		RecipeKey.push_back(sampler.white);
		RecipeKey.push_back(static_cast<std::uint32_t>(sampler.states.size()));
		for (const auto &[state, value] : sampler.states)
		{
			RecipeKey.push_back(state);
			RecipeKey.push_back(value);
		}
	}
	if (const auto found = Recipes.find(RecipeKey); found != Recipes.end())
		return found->second.get();
	++RecipeMisses;

	const auto refuse = [&](const char *reason, const std::string &detail = {}) -> EffectRecipe * {
		Refuse(reason, detail);
		return nullptr;
	};
	if (fixed.render[D3DRS_ZBIAS] || fixed.render[D3DRS_CLIPPLANEENABLE])
		return refuse("normalmapped-clipping-or-depth-bias");
	const auto decoded = Decode_Pass(fixed);
	if (!decoded)
		return refuse("normalmapped-render-state");
	RetailShader::PassRecord pass;
	pass.state = *decoded;
	for (const StateMapping field : {StateMapping{D3DRS_ALPHATESTENABLE, Effect_Operation("D3DRS_ALPHATESTENABLE")},
		StateMapping{D3DRS_ALPHAREF, Effect_Operation("D3DRS_ALPHAREF")},
		StateMapping{D3DRS_ALPHAFUNC, Effect_Operation("D3DRS_ALPHAFUNC")}})
	{
		RetailShader::StateInput input;
		input.operation = field.operation;
		if (!RetailShader::applyState(pass, input, fixed.render[field.state]))
			return refuse("normalmapped-alpha-state");
	}

	auto recipe = std::make_unique<EffectRecipe>();
	recipe->state = pass.state;
	recipe->vertexHash = vertexHash;
	recipe->pixelHash = pixelHash;
	const unsigned firstSamplerOperation = Effect_Operation("AddressU");
	for (const auto &sampler : draw.samplers)
	{
		RetailShader::PassRecord states;
		for (const auto &[state, value] : sampler.states)
		{
			RetailShader::StateInput input;
			input.operation = firstSamplerOperation + state - 1;
			input.index = sampler.slot;
			if (!RetailShader::applyState(states, input, value))
				return refuse("normalmapped-sampler-state", RetailShader::effectState(input.operation).name);
		}
		const auto defaults = RetailPass::worldSamplerDefaults(maxAnisotropy);
		std::vector<RetailPass::Issue> issues;
		const auto samplerDesc = states.samplers.empty() ? defaults : RetailPass::samplerFor(
			states.samplers.front().second, defaults, &issues);
		if (!issues.empty())
			return refuse("normalmapped-sampler-state", issues.front().reason);
		recipe->samplers[sampler.slot] = Device.Create_Sampler(samplerDesc);
		if (!recipe->samplers[sampler.slot])
			return refuse("normalmapped-sampler");
		recipe->sampled[sampler.slot] = true;
		recipe->bound.kinds[sampler.slot] = Render::TextureKind::Texture2D;
	}

	std::string error;
	auto *library = W3DShaderLibrary::Get();
	const auto *vertex = library ? library->shaderFor(draw.vertex.tokens, draw.vertex.hashes, {}, error) : nullptr;
	const auto *pixel = vertex ? library->shaderFor(draw.pixel.tokens, draw.pixel.hashes, RetailPass::optionsFor(pass.state, recipe->bound, true), error) : nullptr;
	if (!vertex || !pixel)
		return refuse("normalmapped-shader", error);
	Render::PipelineDesc base;
	base.vertexShader = Shader(Render::ShaderStage::Vertex, vertexHash, *vertex, error);
	base.pixelShader = Shader(Render::ShaderStage::Pixel, pixelHash, *pixel, error);
	if (!base.vertexShader || !base.pixelShader)
		return refuse("normalmapped-shader", error);
	auto [layout, inserted] = EffectLayouts.try_emplace(std::pair{base.vertexShader.value, draw.defaultMesh});
	if (inserted)
	{
		std::vector<Render::ShaderInput> inputs;
		for (const auto &input : vertex->translation.shaderInterface.inputs)
		{
			Render::VertexUsage usage;
			if (!Render::Usage_From_D3D(input.usage, usage))
				return refuse("normalmapped-layout");
			inputs.push_back({input.location, usage, input.usageIndex});
		}
		Render::VertexLayoutDesc desc;
		const auto format = draw.defaultMesh ? Render::EffectVertexFormat::DefaultMesh : Render::EffectVertexFormat::Model;
		if (!Render::Effect_Layout(Render::Effect_Elements(format), inputs, desc))
			return refuse("normalmapped-layout");
		layout->second = Cache.Layout(desc);
	}
	if (!layout->second)
		return refuse("normalmapped-layout");
	base.vertexLayout = layout->second;
	base.targets = Targets;
	base.label = draw.defaultMesh ? "default mesh effect" : "normalmapped effect";
	std::vector<RetailPass::Issue> issues;
	recipe->desc = RetailPass::worldPipelineFor(pass.state, base, &issues);
	if (!issues.empty())
		return refuse("normalmapped-pipeline-state", issues.front().reason);
	recipe->pipeline = Cache.Pipeline(recipe->desc, &error);
	if (!recipe->pipeline)
		return refuse("normalmapped-pipeline", error);
	recipe->vertexLayout = RetailShader::uniformLayout(vertex->translation.shaderInterface);
	recipe->pixelLayout = RetailShader::uniformLayout(pixel->translation.shaderInterface);
	RetailPass::fixedUniformsFor(pass.state, recipe->fixed);
	recipe->vertexPlan = RetailFX::planFor(draw.vertex);
	recipe->pixelPlan = RetailFX::planFor(draw.pixel);
	return Recipes.emplace(RecipeKey, std::move(recipe)).first->second.get();
}

void W3DLayerMeshDraw::Create_Instanced_Effect(EffectRecipe &recipe, const RetailFX::LayerMeshDraw &draw)
{
	recipe.instancedTried = true;
	auto *library = W3DShaderLibrary::Get();
	if (!library)
		return;
	RetailShader::Options vertexOptions;
	vertexOptions.instance.floats = RetailFX::instancedRegisters(draw.vertex, recipe.vertexPlan);
	vertexOptions.instance.skinned = draw.source.instances && draw.source.instances->tree;
	vertexOptions.instance.storage = draw.source.instances != nullptr;
	RetailShader::Options pixelOptions = RetailPass::optionsFor(recipe.state, recipe.bound, true);
	pixelOptions.instance.floats = RetailFX::instancedRegisters(draw.pixel, recipe.pixelPlan);
	pixelOptions.instance.storage = vertexOptions.instance.storage;
	std::string error;
	const auto *pixel = library->shaderFor(draw.pixel.tokens, draw.pixel.hashes, pixelOptions, error);
	if (!pixel)
		return static_cast<void>(Refuse("normalmapped-instanced-shader", error));
	const auto &pixelInterface = pixel->translation.shaderInterface;
	vertexOptions.instance.forwardIndex = pixelInterface.instanceSlots != 0;
	const auto *vertex = library->shaderFor(draw.vertex.tokens, draw.vertex.hashes, vertexOptions, error);
	if (!vertex)
		return static_cast<void>(Refuse("normalmapped-instanced-shader", error));
	const auto &vertexInterface = vertex->translation.shaderInterface;
	if (!vertexInterface.instanceRefusal.empty() || !pixelInterface.instanceRefusal.empty() ||
		!Same_Layout(RetailShader::uniformLayout(vertexInterface), recipe.vertexLayout) ||
		!Same_Layout(RetailShader::uniformLayout(pixelInterface), recipe.pixelLayout))
		return;
	Render::PipelineDesc desc = recipe.desc;
	desc.vertexShader = Cache.Shader(Render::ShaderStage::Vertex, recipe.vertexHash, *vertex, "mesh vertex instanced", &error);
	desc.pixelShader = Cache.Shader(Render::ShaderStage::Pixel, recipe.pixelHash, *pixel, "mesh pixel instanced", &error);
	if (!desc.vertexShader || !desc.pixelShader)
		return static_cast<void>(Refuse("normalmapped-instanced-shader", error));
	if (vertexInterface.instanceIndex)
	{
		std::vector<Render::ShaderInput> inputs;
		for (const auto &input : vertexInterface.inputs)
		{
			Render::VertexUsage usage;
			if (!Render::Usage_From_D3D(input.usage, usage))
				return;
			inputs.push_back({input.location, usage, input.usageIndex});
		}
		Render::VertexLayoutDesc layout;
		const auto format = draw.defaultMesh ? Render::EffectVertexFormat::DefaultMesh : Render::EffectVertexFormat::Model;
		if (!Render::Effect_Layout(Render::Effect_Elements(format), inputs, layout) ||
			layout.attributeCount >= Render::MaxVertexAttributes || layout.streamCount != 1)
			return;
		if (vertexInterface.skinned)
		{
			if (!Render::Add_Skin_Stream(layout))
				return;
		}
		else if (!vertexInterface.instanceStorage)
		{
			layout.attributes[layout.attributeCount++] =
				{RetailShader::instanceIndexLocation, 1, 0, Render::AttributeFormat::UByte4};
			layout.streams[1].stride = 4;
			layout.streamCount = 2;
		}
		desc.vertexLayout = Cache.Layout(layout);
		if (!desc.vertexLayout)
			return;
	}
	desc.label = draw.defaultMesh ? "default mesh effect instanced" : "normalmapped effect instanced";
	recipe.instancedPipeline = Cache.Pipeline(desc, &error);
	if (!recipe.instancedPipeline)
		return static_cast<void>(Refuse("normalmapped-instanced-pipeline", error));
	const auto slots = [](const RetailShader::Interface &interface, std::vector<unsigned> &registers,
		std::vector<Render::MeshRunRegisters> &ranges) {
		for (unsigned reg = 0; reg < interface.instanceRegisters.size(); ++reg)
			if (interface.instanceRegisters.test(reg))
				registers.push_back(reg);
		for (const auto &[first, last] : interface.instanceRanges())
			ranges.push_back({first, last - first + 1});
	};
	slots(vertexInterface, recipe.vertexSlots, recipe.vertexRanges);
	slots(pixelInterface, recipe.pixelSlots, recipe.pixelRanges);
}

bool W3DLayerMeshDraw::View_Cache_Current()
{
	if (ViewRegisters.valid && std::memcmp(&ViewRegisters.sourceView, &view[0][0], sizeof(ViewRegisters.sourceView)) == 0 &&
		std::memcmp(&ViewRegisters.sourceProjection, &projection[0][0], sizeof(ViewRegisters.sourceProjection)) == 0)
		return true;
	ViewRegisters.valid = false;
	std::memcpy(&ViewRegisters.sourceView, &view[0][0], sizeof(ViewRegisters.sourceView));
	std::memcpy(&ViewRegisters.sourceProjection, &projection[0][0], sizeof(ViewRegisters.sourceProjection));
	D3DXMATRIX viewMatrix, projectionMatrix, inverseView;
	std::memcpy(&viewMatrix, &view[0][0], sizeof(viewMatrix));
	std::memcpy(&projectionMatrix, &projection[0][0], sizeof(projectionMatrix));
	if (!D3DXMatrixInverse(&inverseView, nullptr, &viewMatrix))
		return false;
	ViewRegisters.view = RetailFX::matrixRegisters(viewMatrix);
	ViewRegisters.projection = RetailFX::matrixRegisters(projectionMatrix);
	ViewRegisters.inverseView = RetailFX::matrixRegisters(inverseView);
	++ViewRegisters.stamp;
	ViewRegisters.valid = true;
	return true;
}

bool W3DLayerMeshDraw::Pack_Effect_Member(const Render::StaticMesh &mesh, const RetailFX::LayerMeshDraw &draw,
	const EffectGroup &group, const RetailFX::MeshEffectParams &params, Render::InstanceDraw &instance)
{
	const auto &shader = *group.recipe;
	auto &key = MemberEffectKey;
	key.clear();
	key.push_back(reinterpret_cast<std::uintptr_t>(&group));
	key.push_back(reinterpret_cast<std::uintptr_t>(params.material));
	for (float value : params.diffuseColor)
		key.push_back(std::bit_cast<std::uint32_t>(value));
	key.push_back(params.useShadows);

	MemberEffectSharedState sharedState;
	sharedState.viewStamp = ViewRegisters.stamp;
	sharedState.shroud = params.shroud;
	sharedState.cloud = params.cloud;
	if (params.useShadows)
	{
		sharedState.shadowTexel = params.shadowTexel;
		sharedState.worldToShadow = params.worldToShadow;
	}

	auto *entry = MemberEffectRecipes.Find(key);
	if (!entry)
	{
		const RetailFX::RecipeStage vertexStage{draw.vertex, shader.vertexPlan, shader.vertexLayout, shader.vertexSlots};
		const RetailFX::RecipeStage pixelStage{draw.pixel, shader.pixelPlan, shader.pixelLayout, shader.pixelSlots};
		entry = &MemberEffectRecipes.Recycle(key);
		entry->state.usable = entry->state.recipe.Rebuild(vertexStage, pixelStage, shader.fixed, params);
		entry->state.shared = sharedState;
		entry->state.uniformStamp = entry->state.usable ? ++NextUniformStamp : 0;
	}
	else if (entry->state.usable && entry->state.shared != sharedState)
	{
		const RetailFX::RecipeStage vertexStage{draw.vertex, shader.vertexPlan, shader.vertexLayout, shader.vertexSlots};
		const RetailFX::RecipeStage pixelStage{draw.pixel, shader.pixelPlan, shader.pixelLayout, shader.pixelSlots};
		entry->state.usable = entry->state.recipe.Update_Shared(vertexStage, pixelStage, shader.fixed, params);
		entry->state.shared = sharedState;
		entry->state.uniformStamp = entry->state.usable ? ++NextUniformStamp : 0;
	}
	const auto &state = entry->state;
	if (!state.usable || !state.recipe.Pack(params, InstanceScratch))
	{
		++MemberEffectFallbacks;
		return false;
	}
	++MemberEffectDraws;
	instance.vertexUniforms = state.recipe.Vertex_Uniforms();
	instance.pixelUniforms = state.recipe.Pixel_Uniforms();
	instance.uniformStamp = state.uniformStamp;
	return true;
}

bool W3DLayerMeshDraw::Effect_Mesh_Draw(const RetailFX::LayerMeshDraw &draw)
{
	if (!Active)
		return false;
	if (!draw.source.instances)
		Flush_Instances();
	if (!viewport.Width || !viewport.Height)
		return Refuse("normalmapped-viewport");
	if (!draw.source.params || draw.vertices.empty() || draw.indices.empty() ||
		draw.vertices.size_bytes() > std::numeric_limits<std::uint32_t>::max() ||
		draw.indices.size_bytes() > std::numeric_limits<std::uint32_t>::max())
		return Refuse("normalmapped-geometry");

	const auto &inherited = DX8Wrapper::Tracked_State();
	std::array<Render::TextureId, Render::MaxPixelTextures> textureIds{};
	for (const auto &sampler : draw.samplers)
	{
		if (sampler.slot >= textureIds.size())
			return Refuse("normalmapped-sampler-slot");
		textureIds[sampler.slot] = sampler.white ? SortedWhite : Textures.Bind(sampler.texture);
		if (!textureIds[sampler.slot])
			return Refuse("normalmapped-texture-source");
	}
	GroupKey.clear();
	GroupKey.push_back(Targets_Key());
	GroupKey.push_back(reinterpret_cast<std::uintptr_t>(&draw.vertex));
	GroupKey.push_back(reinterpret_cast<std::uintptr_t>(&draw.pixel));
	GroupKey.push_back(draw.defaultMesh);
	GroupKey.push_back(draw.source.instances ? (draw.source.instances->tree ? 1 : 2) : 0);
	static const auto defaults = Default_Render_States();
	for (const unsigned slot : EffectRenderStates)
		GroupKey.push_back(inherited.Value(Render::Render_State_Slot(slot)).value_or(defaults[slot]));
	for (const unsigned slot : EffectFogStates)
		GroupKey.push_back(inherited.Value(Render::Render_State_Slot(slot)).value_or(defaults[slot]));
	GroupKey.push_back(draw.states.size());
	unsigned maxAnisotropy = 1;
	for (const auto &[slot, value] : draw.states)
		GroupKey.push_back((std::uint64_t(slot) << 32) | value);
	for (const auto &sampler : draw.samplers)
	{
		maxAnisotropy = std::max(maxAnisotropy,
			static_cast<unsigned>(inherited.Value(Render::Stage_State_Slot(sampler.slot, D3DTSS_MAXANISOTROPY)).value_or(1)));
		GroupKey.push_back((std::uint64_t(sampler.slot) << 1) | sampler.white);
		GroupKey.push_back(textureIds[sampler.slot].value);
		GroupKey.push_back(sampler.states.size());
		for (const auto &[state, value] : sampler.states)
			GroupKey.push_back((std::uint64_t(state) << 32) | value);
	}
	GroupKey.push_back(maxAnisotropy);
	auto *group = Groups.Find(GroupKey);
	if (!group)
	{
		RetailShader::FixedDrawState fixed;
		fixed.render = defaults;
		for (const unsigned slot : EffectRenderStates)
			fixed.render[slot] = inherited.Value(Render::Render_State_Slot(slot)).value_or(defaults[slot]);
		for (const unsigned slot : EffectFogStates)
			fixed.render[slot] = inherited.Value(Render::Render_State_Slot(slot)).value_or(defaults[slot]);
		EffectGroup state;
		state.fog = RetailFX::fogBindings(fixed.render[D3DRS_FOGENABLE], fixed.render[D3DRS_FOGCOLOR],
			fixed.render[D3DRS_FOGSTART], fixed.render[D3DRS_FOGEND]);
		for (const auto &[slot, value] : draw.states)
		{
			if (slot >= fixed.render.size())
				return Refuse("normalmapped-render-state");
			fixed.render[slot] = value;
		}

		state.recipe = Effect_Recipe(draw, fixed, textureIds, maxAnisotropy);
		if (!state.recipe)
			return false;
		for (unsigned slot = 0; slot < state.textures.size(); ++slot)
			if (state.recipe->sampled[slot])
				state.textures[slot] = {textureIds[slot], state.recipe->samplers[slot]};
		group = &Groups.Insert(GroupKey, std::move(state));
	}
	const EffectGroup &groupState = group->state;
	EffectRecipe *recipe = groupState.recipe;
	const auto &fog = groupState.fog;
	if (RenderStats::instance().keysEnabled.load(std::memory_order_relaxed))
	{
		std::uint64_t key = RenderStats::combine(0, reinterpret_cast<std::uintptr_t>(recipe));
		for (const auto id : textureIds)
			key = RenderStats::combine(key, id.value);
		key = RenderStats::combine(key, reinterpret_cast<std::uintptr_t>(draw.indices.data()));
		RenderStats::instance().noteMeshDraw(key);
	}

	if (!View_Cache_Current())
		return Refuse("normalmapped-view");
	RetailFX::MeshEffectParams params = *draw.source.params;
	params.view = ViewRegisters.view;
	params.projection = ViewRegisters.projection;
	params.inverseView = ViewRegisters.inverseView;
	std::copy(fog.begin(), fog.end(), params.fog.begin());
	static thread_local RetailFX::Registers vertexScratch, pixelScratch;
	auto &vertexUniforms = UniformScratch[0];
	auto &pixelUniforms = UniformScratch[1];
	bool legacyStateEqual = false;
	const auto packFull = [&](std::vector<float> *vertexInstance, std::vector<float> *pixelInstance, bool zeroInstanceSlots, bool checkLegacy) {
		static const RetailShader::FixedState noFixedState;
		const RetailFX::RecipeStage vertexStage{draw.vertex, recipe->vertexPlan, recipe->vertexLayout, recipe->vertexSlots};
		const RetailFX::RecipeStage pixelStage{draw.pixel, recipe->pixelPlan, recipe->pixelLayout, recipe->pixelSlots};
		bool vertexEqual = false;
		bool pixelEqual = false;
		if (!RetailFX::packStageFull(vertexStage, noFixedState, params, vertexScratch, vertexUniforms, vertexInstance, zeroInstanceSlots,
			checkLegacy ? &draw.legacyVertexRegisters : nullptr, checkLegacy ? &vertexEqual : nullptr))
			return false;
		if (!RetailFX::packStageFull(pixelStage, recipe->fixed, params, pixelScratch, pixelUniforms, pixelInstance, zeroInstanceSlots,
			checkLegacy ? &draw.legacyPixelRegisters : nullptr, checkLegacy ? &pixelEqual : nullptr))
			return false;
		legacyStateEqual = vertexEqual && pixelEqual;
		return true;
	};

	const auto &textures = groupState.textures;

	if (const auto *source = draw.source.instances)
	{
		const auto *mesh = source->tree
			? SkinMeshes.Find_Detailed(source->geometry, std::as_bytes(draw.vertices), draw.indices)
			: SkinMeshes.Find_Rigid(source->rigid, std::as_bytes(draw.vertices), draw.indices);
		if (!mesh)
			return Refuse("mesh-instance-geometry");
		std::optional<std::uint32_t> palette;
		if (source->tree)
		{
			if (mesh->highestBone >= static_cast<unsigned>(source->tree->Num_Pivots()))
				return Refuse("skin-instance-bone");
			palette = Palettes.Add(*source->tree);
			if (!palette)
				return Refuse("skin-instance-palette");
		}
		if (!recipe->instancedTried)
			Create_Instanced_Effect(*recipe, draw);
		if (!recipe->instancedPipeline)
			return Refuse("skin-instance-pipeline");


		Render::InstanceDraw instance;
		instance.state.pipeline = recipe->instancedPipeline;
		instance.state.textures = textures;
		instance.state.viewport = {float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height),
			viewport.MinZ, viewport.MaxZ};
		instance.state.stencilReference = recipe->state.stencilReference.value_or(0);
		instance.mesh = mesh;
		instance.indexCount = mesh->indexCount;
		instance.palette = palette;
		if (!Pack_Effect_Member(*mesh, draw, groupState, params, instance))
		{
			if (!packFull(&InstanceScratch[0], &InstanceScratch[1], true, false))
				return Refuse("normalmapped-registers");
			instance.vertexUniforms = vertexUniforms;
			instance.pixelUniforms = pixelUniforms;
		}
		instance.vertexInstance = InstanceScratch[0];
		instance.pixelInstance = InstanceScratch[1];
		instance.ordered = PreparingEffectBatch || !recipe->desc.depthStencil.depthWrite ||
			recipe->desc.depthStencil.stencilTest || recipe->desc.blend[0].enabled;
		if (!source->sortedBounds)
			Runs.Flush();
		const bool queued = source->sortedBounds
			? SortingRendererClass::Insert_Mesh(instance, *source->sortedBounds, Sorted_Coverage(instance, *source->sortedBounds))
			: (PreparingEffectBatch ? InstancePair : Instances).Append(instance);
		if (!queued)
			return Refuse("skin-instance-record");
		++Submitted;
		if (!draw.defaultMesh)
			++EffectSubmitted;
		return true;
	}

	Geometry geometry;
	if (draw.source.heldSerial)
	{
		geometry.vertices.buffer = Buffers.Find_Rigid_Vertex(draw.source.heldSerial);
		geometry.indices = Buffers.Find_Rigid_Index(draw.source.heldSerial);
	}
	const bool held = geometry.vertices.buffer && geometry.indices;
	const bool runMesh = Replaces_Retail_Mesh() && !Wants_Picture();
	if (runMesh && !recipe->instancedTried && !held)
		Create_Instanced_Effect(*recipe, draw);

	if (!packFull(runMesh ? &InstanceScratch[0] : nullptr, runMesh ? &InstanceScratch[1] : nullptr, false, Wants_Picture()))
		return Refuse("normalmapped-registers");

	if (runMesh)
	{
		auto &vertexInstance = InstanceScratch[0];
		auto &pixelInstance = InstanceScratch[1];
		Render::MeshRunDraw run;
		run.state.pipeline = recipe->pipeline;
		run.state.instancedPipeline = recipe->instancedPipeline;
		run.state.textures = textures;
		run.state.viewport = {float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height),
			viewport.MinZ, viewport.MaxZ};
		run.state.stencilReference = recipe->state.stencilReference.value_or(0);
		run.state.label = draw.label;
		run.indices = draw.indices;
		run.vertexUniforms = vertexUniforms;
		run.pixelUniforms = pixelUniforms;
		run.vertexInstanced = recipe->vertexRanges;
		run.pixelInstanced = recipe->pixelRanges;
		run.vertexInstance = vertexInstance;
		run.pixelInstance = pixelInstance;
		if (PreparingEffectBatch)
		{
			Pair.push_back({run, vertexUniforms, pixelUniforms, vertexInstance, pixelInstance,
				draw.vertices, recipe, geometry, held, draw.defaultMesh});
			return true;
		}
		if (held)
		{
			if (!Runs.Submit(run, {geometry.vertices, geometry.indices, geometry.indexOffset}))
				return Refuse("retail-mesh-submit");
		}
		else
		{
			const auto target = Runs.Vertex_Target(static_cast<std::uint32_t>(draw.vertices.size()),
				sizeof(RetailFX::NormalMappedVertex));
			if (target.empty())
				return Refuse("normalmapped-geometry");
			if (target.data() != reinterpret_cast<const std::uint8_t *>(draw.vertices.data()))
				std::memcpy(target.data(), draw.vertices.data(), draw.vertices.size_bytes());
			if (!Runs.Append(run))
				return Refuse("normalmapped-geometry");
		}
		++Submitted;
		if (!draw.defaultMesh)
			++EffectSubmitted;
		return true;
	}

	Runs.Flush();
	PreparedEffect prepared;
	prepared.textures = textures;
	prepared.geometry = geometry;
	const auto upload = [&](const std::vector<std::uint8_t> &bytes) -> Render::UniformBinding {
		const auto size = static_cast<std::uint32_t>(bytes.size());
		const auto allocation = Device.Allocate_Transient(Render::BufferUsage::Uniform, size);
		if (!allocation)
			return {};
		std::memcpy(allocation.cpu, bytes.data(), bytes.size());
		return {allocation.buffer, allocation.offset, size};
	};
	prepared.vertexUniforms = upload(vertexUniforms);
	prepared.pixelUniforms = upload(pixelUniforms);
	if (!prepared.vertexUniforms.buffer || !prepared.pixelUniforms.buffer)
		return Refuse("normalmapped-uniforms");
	if (!held)
	{
		const auto vb = Device.Allocate_Transient(Render::BufferUsage::Vertex, static_cast<std::uint32_t>(draw.vertices.size_bytes()));
		const auto ib = Device.Allocate_Transient(Render::BufferUsage::Index, static_cast<std::uint32_t>(draw.indices.size_bytes()));
		if (!vb || !ib)
			return Refuse("normalmapped-geometry");
		std::memcpy(vb.cpu, draw.vertices.data(), draw.vertices.size_bytes());
		std::memcpy(ib.cpu, draw.indices.data(), draw.indices.size_bytes());
		prepared.geometry.vertices = {vb.buffer, vb.offset};
		prepared.geometry.indices = ib.buffer;
		prepared.geometry.indexOffset = ib.offset;
	}

	prepared.pipeline = recipe->pipeline;
	prepared.label = draw.label;
	prepared.indexCount = static_cast<unsigned>(draw.indices.size());
	prepared.stencilReference = recipe->state.stencilReference.value_or(0);
	prepared.defaultMesh = draw.defaultMesh;
	if (Wants_Picture())
	{
		auto &row = prepared.audit.emplace();
		row.model = draw.label;
		row.vertices = prepared.geometry.vertices.buffer;
		row.indices = prepared.geometry.indices;
		row.vertexOffset = prepared.geometry.vertices.offset;
		row.indexOffset = prepared.geometry.indexOffset;
		const auto *vertices = reinterpret_cast<const std::uint8_t *>(draw.vertices.data());
		const auto *indices = reinterpret_cast<const std::uint8_t *>(draw.indices.data());
		row.vertexBytes.assign(vertices, vertices + draw.vertices.size_bytes());
		row.indexBytes.assign(indices, indices + draw.indices.size_bytes());
		row.stateEqual = legacyStateEqual;
		prepared.vertexHash = recipe->vertexHash;
		prepared.pixelHash = recipe->pixelHash;
		prepared.vertexCount = static_cast<unsigned>(draw.vertices.size());
		prepared.meshPass = draw.source.meshPass;
		prepared.material = draw.source.material;
		prepared.held = held;
	}
	if (!PreparingEffectBatch)
		return Submit_Effect(prepared);
	if (!Device.Set_Textures(Render::ShaderStage::Pixel, 0, textures.data(), static_cast<unsigned>(textures.size())))
		return Refuse("normalmapped-texture-binding");
	EffectBatch.push_back(std::move(prepared));
	return true;
}

bool W3DLayerMeshDraw::Submit_Effect(PreparedEffect &prepared)
{
	Runs.Flush();
	const auto &textures = prepared.textures;
	if (!Device.Set_Textures(Render::ShaderStage::Pixel, 0, textures.data(), static_cast<unsigned>(textures.size())))
		return Refuse("normalmapped-texture-binding");
	const auto &geometry = prepared.geometry;
	Device.Push_Label(prepared.label);
	Device.Set_Pipeline(prepared.pipeline);
	Device.Set_Viewport({float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height), viewport.MinZ, viewport.MaxZ});
	Device.Set_Scissor({static_cast<int>(viewport.X), static_cast<int>(viewport.Y), viewport.Width, viewport.Height});
	Device.Set_Depth_Bias({});
	Device.Set_Stencil_Reference(prepared.stencilReference);
	Device.Set_Vertex_Buffers(0, &geometry.vertices, 1);
	Device.Set_Index_Buffer(geometry.indices, geometry.indexOffset, Render::IndexFormat::UInt32);
	Device.Set_Uniforms(Render::ShaderStage::Vertex, prepared.vertexUniforms);
	Device.Set_Uniforms(Render::ShaderStage::Pixel, prepared.pixelUniforms);
	const bool replace = Replaces_Retail_Mesh();
	const bool submitted = !replace || Device.Try_Draw_Indexed({prepared.indexCount});
	if (!replace)
		Device.Draw_Indexed({prepared.indexCount});
	Device.Pop_Label();
	if (!submitted)
		return Refuse("retail-mesh-submit");
	++Submitted;
	if (!prepared.defaultMesh)
		++EffectSubmitted;
	if (prepared.audit)
	{
		const auto auditRow = AuditRows.size();
		AuditRows.push_back(std::move(*prepared.audit));
		std::fprintf(stderr, "TEST layer-%s-row frame=%u row=%zu pass=%u material=%u variant=%s vs=%016llx ps=%016llx vertices=%u indices=%u held=%d\n",
			prepared.defaultMesh ? "default-mesh" : "normalmapped", Frame, auditRow, prepared.meshPass, prepared.material, prepared.label,
			static_cast<unsigned long long>(prepared.vertexHash), static_cast<unsigned long long>(prepared.pixelHash),
			prepared.vertexCount, prepared.indexCount, prepared.held);
	}
	return true;
}

bool W3DLayerMeshDraw::Effect_Gpu_Particle_Draw(const RetailFX::LayerGpuParticleDraw &draw)
{
	if (!Active)
		return false;
	Runs.Flush();
	if (!viewport.Width || !viewport.Height)
		return Refuse("gpu-particle-viewport");
	if (draw.vertices.empty() || draw.indices.empty() ||
		draw.vertices.size_bytes() > std::numeric_limits<std::uint32_t>::max() ||
		draw.indices.size_bytes() > std::numeric_limits<std::uint32_t>::max())
		return Refuse("gpu-particle-geometry");

	RetailShader::FixedDrawState fixed;
	fixed.render = Default_Render_States();
	for (const auto &[slot, value] : draw.states)
	{
		if (slot >= fixed.render.size())
			return Refuse("gpu-particle-render-state");
		fixed.render[slot] = value;
	}
	const auto decoded = Decode_Pass(fixed);
	if (!decoded)
		return Refuse("gpu-particle-render-state");
	RetailShader::PassRecord pass;
	pass.state = *decoded;

	std::array<Render::TextureBinding, Render::MaxPixelTextures> textures{};
	RetailPass::BoundStages bound;
	const unsigned firstSamplerOperation = Effect_Operation("AddressU");
	for (const auto &sampler : draw.samplers)
	{
		if (sampler.slot >= textures.size())
			return Refuse("gpu-particle-sampler-slot");
		const auto texture = sampler.white ? SortedWhite : Textures.Bind(sampler.texture);
		if (!texture)
			return Refuse("gpu-particle-texture-source");
		RetailShader::PassRecord recipe;
		for (const auto &[state, value] : sampler.states)
		{
			RetailShader::StateInput input;
			input.operation = firstSamplerOperation + state - 1;
			input.index = sampler.slot;
			if (!RetailShader::applyState(recipe, input, value))
				return Refuse("gpu-particle-sampler-state", RetailShader::effectState(input.operation).name);
		}
		Render::SamplerDesc defaults;
		defaults.minFilter = defaults.magFilter = Render::Filter::Nearest;
		defaults.mipFilter = Render::MipFilter::None;
		std::vector<RetailPass::Issue> issues;
		const auto samplerDesc = recipe.samplers.empty() ? defaults : RetailPass::samplerFor(
			recipe.samplers.front().second, defaults, &issues);
		if (!issues.empty())
			return Refuse("gpu-particle-sampler-state", issues.front().reason);
		textures[sampler.slot] = {texture, Device.Create_Sampler(samplerDesc)};
		if (!textures[sampler.slot].sampler)
			return Refuse("gpu-particle-sampler");
		bound.kinds[sampler.slot] = Render::TextureKind::Texture2D;
	}

	std::string error;
	auto *library = W3DShaderLibrary::Get();
	const auto *vertex = library ? library->shaderFor(draw.vertex.tokens, draw.vertex.hashes, {}, error) : nullptr;
	const auto *pixel = vertex ? library->shaderFor(draw.pixel.tokens, draw.pixel.hashes, RetailPass::optionsFor(pass.state, bound, true), error) : nullptr;
	if (!vertex || !pixel)
		return Refuse("gpu-particle-shader", error);
	const auto vertexHash = draw.vertex.hashes.bytecode;
	const auto pixelHash = draw.pixel.hashes.bytecode;
	Render::PipelineDesc base;
	base.vertexShader = Shader(Render::ShaderStage::Vertex, vertexHash, *vertex, error);
	base.pixelShader = Shader(Render::ShaderStage::Pixel, pixelHash, *pixel, error);
	if (!base.vertexShader || !base.pixelShader)
		return Refuse("gpu-particle-shader", error);
	auto [layout, inserted] = GpuParticleLayouts.try_emplace(base.vertexShader.value);
	if (inserted)
	{
		std::vector<Render::ShaderInput> inputs;
		for (const auto &input : vertex->translation.shaderInterface.inputs)
		{
			Render::VertexUsage usage;
			if (!Render::Usage_From_D3D(input.usage, usage))
				return Refuse("gpu-particle-layout");
			inputs.push_back({input.location, usage, input.usageIndex});
		}
		Render::VertexLayoutDesc desc;
		if (!Render::Effect_Layout(Render::Effect_Elements(Render::EffectVertexFormat::GpuParticle), inputs, desc))
			return Refuse("gpu-particle-layout");
		layout->second = Cache.Layout(desc);
	}
	if (!layout->second)
		return Refuse("gpu-particle-layout");
	base.vertexLayout = layout->second;
	base.targets = Targets;
	base.label = draw.label ? draw.label : "gpu particles";
	std::vector<RetailPass::Issue> issues;
	const auto desc = RetailPass::worldPipelineFor(pass.state, base, &issues);
	if (!issues.empty())
		return Refuse("gpu-particle-pipeline-state", issues.front().reason);
	const auto pipeline = Cache.Pipeline(desc, &error);
	if (!pipeline)
		return Refuse("gpu-particle-pipeline", error);

	RetailShader::Constants vs, ps;
	Apply_Registers(draw.vertexRegisters, vs);
	Apply_Registers(draw.pixelRegisters, ps);
	RetailPass::fixedUniformsFor(pass.state, ps.fixed);
	const auto vertexUniforms = Pack_Uniforms(Device, vertex->translation.shaderInterface, vs);
	const auto pixelUniforms = Pack_Uniforms(Device, pixel->translation.shaderInterface, ps);
	if (!vertexUniforms.buffer || !pixelUniforms.buffer)
		return Refuse("gpu-particle-uniforms");

	const auto vb = Device.Allocate_Transient(Render::BufferUsage::Vertex, static_cast<std::uint32_t>(draw.vertices.size_bytes()));
	const auto ib = Device.Allocate_Transient(Render::BufferUsage::Index, static_cast<std::uint32_t>(draw.indices.size_bytes()));
	if (!vb || !ib)
		return Refuse("gpu-particle-geometry");
	std::memcpy(vb.cpu, draw.vertices.data(), draw.vertices.size_bytes());
	std::memcpy(ib.cpu, draw.indices.data(), draw.indices.size_bytes());

	if (!Device.Set_Textures(Render::ShaderStage::Pixel, 0, textures.data(), static_cast<unsigned>(textures.size())))
		return Refuse("gpu-particle-texture-binding");
	const Render::VertexBufferBinding vertexBinding{vb.buffer, vb.offset};
	Device.Push_Label(base.label);
	Device.Set_Pipeline(pipeline);
	Device.Set_Viewport({float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height), viewport.MinZ, viewport.MaxZ});
	Device.Set_Scissor({static_cast<int>(viewport.X), static_cast<int>(viewport.Y), viewport.Width, viewport.Height});
	Device.Set_Depth_Bias({});
	Device.Set_Stencil_Reference(pass.state.stencilReference.value_or(0));
	Device.Set_Vertex_Buffers(0, &vertexBinding, 1);
	Device.Set_Index_Buffer(ib.buffer, ib.offset, Render::IndexFormat::UInt16);
	Device.Set_Uniforms(Render::ShaderStage::Vertex, vertexUniforms);
	Device.Set_Uniforms(Render::ShaderStage::Pixel, pixelUniforms);
	const bool submitted = Device.Try_Draw_Indexed({static_cast<std::uint32_t>(draw.indices.size())});
	Device.Pop_Label();
	if (!submitted)
		return Refuse("gpu-particle-submit");
	++Submitted;
	return true;
}

bool W3DLayerMeshDraw::Prepare_Fixed_Pipeline(const DX8MeshDraw &draw, RetailShader::FixedDrawState &fixed,
	unsigned fvf, unsigned stride, FixedPipeline &result)
{
	std::string error;
	const auto *elements = Fvf_Elements(fvf, stride, error);
	const auto layout = Cache.Fvf_Layout(fvf);
	if (!elements || !layout)
		return Refuse("vertex-layout", error);

	fixed.elements = *elements;
	if (!viewport.Width || !viewport.Height)
		return Refuse("viewport");
	if (!fixed.render[D3DRS_CLIPPING] || fixed.render[D3DRS_CLIPPLANEENABLE] || fixed.render[D3DRS_ZBIAS])
		return Refuse("clipping-or-depth-bias");
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		if (const auto *mirror = Textures.Find(draw.textures[stage]))
			fixed.textures[stage] = Fixed_Texture_Kind(mirror->plan.desc.kind);
		else if (!draw.textures[stage])
			fixed.unboundTextures |= 1u << stage;

	const auto state = Decode_Pass(fixed);
	if (!state)
		return Refuse("render-state");
	auto *library = W3DShaderLibrary::Get();
	const auto program = library ? library->fixedFor(fixed, false, error) : std::nullopt;
	if (!program)
		return Refuse("fixed-function", error);
	const auto &vertexShader = program->vertex->translation;
	const auto &pixelShader = program->pixel->translation;

	std::array<Render::TextureBinding, RetailShader::fixedStageCount> textures{};
	for (const auto &use : pixelShader.shaderInterface.textures)
	{
		const unsigned slot = use.slot;
		if (slot >= textures.size() || !draw.textures[slot])
		{
			if (Wants_Picture() && slot < textures.size())
				std::fprintf(stderr,
					"TEST layer-mesh-unsourced-sample frame=%u model=%s slot=%u color_op=%u alpha_op=%u color_arg1=%u color_arg2=%u alpha_arg1=%u alpha_arg2=%u\n",
					Frame, draw.model ? draw.model->Get_Name() : "sorted-fixed", slot, fixed.stage[slot][D3DTSS_COLOROP],
					fixed.stage[slot][D3DTSS_ALPHAOP], fixed.stage[slot][D3DTSS_COLORARG1], fixed.stage[slot][D3DTSS_COLORARG2],
					fixed.stage[slot][D3DTSS_ALPHAARG1], fixed.stage[slot][D3DTSS_ALPHAARG2]);
			return Refuse("texture-source");
		}
		const auto sampler = Decode_Sampler(fixed, slot);
		if (!sampler)
			return Refuse("sampler-state");
		textures[slot] = {Textures.Bind(draw.textures[slot]), Device.Create_Sampler(*sampler)};
		if (!textures[slot].texture || !textures[slot].sampler)
			return Refuse("texture-or-sampler");
	}

	Render::PipelineDesc base;
	base.vertexShader = Shader(Render::ShaderStage::Vertex, program->vertexKey, *program->vertex, error);
	if (!base.vertexShader)
		return Refuse("vertex-shader", error);
	base.pixelShader = Shader(Render::ShaderStage::Pixel, program->pixelKey, *program->pixel, error);
	if (!base.pixelShader)
		return Refuse("pixel-shader", error);
	base.vertexLayout = layout;
	base.targets = Targets;
	base.topology = draw.topology == D3DPT_TRIANGLESTRIP ? Render::Topology::TriangleStrip : Render::Topology::TriangleList;
	base.label = draw.pointParticles ? "point particles" : "mesh fixed";
	std::vector<RetailPass::Issue> issues;
	const auto desc = RetailPass::worldPipelineFor(*state, base, &issues);
	if (!issues.empty())
		return Refuse("pipeline-state", issues.front().reason);
	const auto pipeline = Cache.Pipeline(desc, &error);
	if (!pipeline)
		return Refuse("pipeline", error);

	result.pipeline = pipeline;
	result.desc = desc;
	std::ranges::copy(textures, result.textures.begin());
	result.vertex = &vertexShader.shaderInterface;
	result.pixel = &pixelShader.shaderInterface;
	result.stencilReference = state->stencilReference.value_or(0);
	return true;
}

std::uint64_t W3DLayerMeshDraw::Targets_Key() const
{
	std::uint64_t key = (static_cast<std::uint64_t>(Targets.colorCount) << 24) |
		(static_cast<std::uint64_t>(Targets.samples) << 16) |
		static_cast<std::uint64_t>(Targets.depth);
	for (std::uint32_t i = 0; i < Targets.colorCount && i < Render::MaxColorTargets; ++i)
		key = (key * 1099511628211ull) ^ static_cast<std::uint64_t>(Targets.color[i]);
	return key;
}

std::array<std::uint32_t, W3DLayerMeshDraw::ViewBlockWords> W3DLayerMeshDraw::View_Block() const
{
	static_assert(sizeof(Matrix4x4) == 16 * sizeof(std::uint32_t));
	std::array<std::uint32_t, ViewBlockWords> block{};
	auto *word = block.data();
	*word++ = (Targets.colorCount << 24) | (Targets.samples << 16) | static_cast<std::uint32_t>(Targets.depth);
	for (std::uint32_t i = 0; i < Render::MaxColorTargets; ++i)
		*word++ = i < Targets.colorCount ? static_cast<std::uint32_t>(Targets.color[i]) : 0u;
	for (const auto value : {viewport.X, viewport.Y, viewport.Width, viewport.Height})
		*word++ = value;
	*word++ = std::bit_cast<std::uint32_t>(viewport.MinZ);
	*word++ = std::bit_cast<std::uint32_t>(viewport.MaxZ);
	const auto addMatrix = [&](const Matrix4x4 &matrix) {
		std::memcpy(word, &matrix[0][0], sizeof(Matrix4x4));
		word += 16;
	};
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		addMatrix(textureTransforms[stage]);
	return block;
}

std::uint32_t W3DLayerMeshDraw::Fixed_View_Id()
{
	const std::uint64_t targetsKey = Targets_Key();
	if (CachedFixedViewVersion == viewBlockVersion && CachedFixedViewTargets == targetsKey)
		return CachedFixedViewId;
	CachedFixedViewId = FixedViews.Id(View_Block());
	CachedFixedViewVersion = viewBlockVersion;
	CachedFixedViewTargets = targetsKey;
	return CachedFixedViewId;
}

std::uint32_t W3DLayerMeshDraw::Fixed_State_Id(const Render::StateBlock &states)
{
	const std::uint64_t version = DX8Wrapper::Mesh_Group_State_Version();
	if (CachedFixedStateValid && CachedFixedStateVersion == version)
		return CachedFixedStateId;
	static const auto defaults = Default_Render_States();
	FixedStateScratch.resize(Render::SnapshotRenderStates + RetailShader::fixedStageCount * Render::SnapshotStageStates);
	auto *out = FixedStateScratch.data();
	for (unsigned i = 0; i < Render::SnapshotRenderStates; ++i)
		out[i] = i == D3DRS_AMBIENT ? 0u : states.Value(Render::Render_State_Slot(i)).value_or(defaults[i]);
	out += Render::SnapshotRenderStates;
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
	{
		const auto stageDefaults = Default_Stage_States(stage);
		for (unsigned i = 0; i < Render::SnapshotStageStates; ++i)
			out[i] = states.Value(Render::Stage_State_Slot(stage, i)).value_or(stageDefaults[i]);
		out += Render::SnapshotStageStates;
	}
	CachedFixedStateId = FixedStates.Id(FixedStateScratch);
	CachedFixedStateVersion = version;
	CachedFixedStateValid = true;
	return CachedFixedStateId;
}

bool W3DLayerMeshDraw::Draw_Fixed_Instance(const DX8MeshDraw &draw, unsigned indexCount, unsigned fvf, unsigned stride)
{
	auto &model = *const_cast<MeshModelClass *>(draw.model);
	const bool skinned = model.Get_Flag(MeshGeometryClass::SKIN);
	const auto registration = DX8MeshRendererClass::Mesh_Registration(model);
	if (!registration || draw.firstIndex < registration->firstIndex)
		return skinned ? Refuse("fixed-instance-geometry") : false;
	if (!skinned)
	{
		fvf = registration->fvf;
		if (!fvf)
			return false;
		stride = FVFInfoClass(fvf).Get_FVF_Size();
	}
	auto &key = MemberFixedKey;
	key.clear();
	key.push_back(Fixed_State_Id(draw.states));
	key.push_back(reinterpret_cast<std::uintptr_t>(&model));
	key.push_back(draw.firstIndex);
	key.push_back(indexCount);
	key.push_back(draw.topology);
	key.push_back(draw.sortedInstance);
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		key.push_back(reinterpret_cast<std::uintptr_t>(draw.textures[stage]));
	for (unsigned i = 0; i < std::size(draw.bindings.Lights); ++i)
		key.push_back(draw.bindings.LightEnable[i] ? draw.bindings.Lights[i].Type : 0);
	key.push_back(Fixed_View_Id());

	if (!CachedFixedProjectionValid ||
		std::memcmp(CachedFixedProjection.data(), &projection[0][0], sizeof(CachedFixedProjection)) != 0)
	{
		std::memcpy(CachedFixedProjection.data(), &projection[0][0], sizeof(CachedFixedProjection));
		++CachedFixedProjectionStamp;
		CachedFixedProjectionValid = true;
	}

	static thread_local RetailShader::FixedDrawState fixed;
	auto *entry = MemberFixedRecipes.Find(key);
	if (!entry)
	{
		const auto *mesh = Fixed_Static_Mesh(model, skinned, draw.sortedInstance);
		if (!mesh || registration->indexCount != mesh->indexCount)
			return skinned ? Refuse("fixed-instance-geometry") : false;
		fixed.points = false;
		fixed.textures = {};
		fixed.unboundTextures = 0;
		Fill_Fixed_State(draw, *this, fixed);
		FixedPipeline prepared;
		if (!Prepare_Fixed_Pipeline(draw, fixed, fvf, stride, prepared))
			return false;
		const auto &[pipeline, desc, textures, vertexInterface, pixelInterface, stencilReference] = prepared;
		const auto &instanced = Fixed_Instanced(pipeline, desc, fixed, fvf, skinned, true);
		if (!instanced.pipeline)
			return Refuse("fixed-instance-pipeline");
		Render::MeshRunState state;
		state.pipeline = instanced.pipeline;
		state.textures = textures;
		state.viewport = {float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height),
			viewport.MinZ, viewport.MaxZ};
		state.stencilReference = stencilReference;
		entry = &MemberFixedRecipes.Recycle(key);
		entry->state.constants.Rebuild(fixed, RetailShader::uniformLayout(*vertexInterface),
			RetailShader::uniformLayout(*pixelInterface), instanced.registers);
		entry->state.state = state;
		entry->state.mesh = mesh;
		entry->state.uniformStamp = ++NextUniformStamp;
		entry->state.projectionStamp = CachedFixedProjectionStamp;
		entry->state.ordered = !desc.depthStencil.depthWrite || desc.depthStencil.stencilTest || desc.blend[0].enabled;
	}
	else
	{
		if (entry->state.projectionStamp != CachedFixedProjectionStamp)
		{
			float proj[4][4];
			Copy_Matrix(projection, proj);
			entry->state.constants.Update_Projection(proj);
			entry->state.uniformStamp = ++NextUniformStamp;
			entry->state.projectionStamp = CachedFixedProjectionStamp;
		}
		Fill_Fixed_Member(draw, *this, fixed);
	}

	const auto &recipe = entry->state;
	std::optional<std::uint32_t> palette;
	if (skinned)
	{
		const auto *container = draw.instanceMesh->Get_Container();
		const auto *tree = container ? container->Get_HTree() : nullptr;
		if (!tree || recipe.mesh->highestBone >= static_cast<unsigned>(tree->Num_Pivots()))
			return Refuse("fixed-skin-geometry");
		palette = Palettes.Add(*tree);
		if (!palette)
			return Refuse("fixed-skin-palette");
	}
	Render::InstanceDraw instance;
	instance.state = recipe.state;
	instance.mesh = recipe.mesh;
	instance.firstIndex = draw.firstIndex - registration->firstIndex;
	instance.indexCount = indexCount;
	instance.palette = palette;
	instance.vertexUniforms = recipe.constants.Vertex_Uniforms();
	instance.pixelUniforms = recipe.constants.Pixel_Uniforms();
	instance.uniformStamp = recipe.uniformStamp;
	instance.ordered = recipe.ordered;
	++MemberFixedDraws;
	if (draw.sortedInstance)
	{
		recipe.constants.Pack(fixed, InstanceScratch[0]);
		instance.vertexInstance = InstanceScratch[0];
		const auto &bounds = draw.instanceMesh->Get_Bounding_Sphere();
		return SortingRendererClass::Insert_Mesh(instance, bounds, Sorted_Coverage(instance, bounds))
			|| Refuse("fixed-sorted-record");
	}
	Runs.Flush();
	const auto records = Instances.Open_Record(instance, recipe.constants.Record_Size(), 0);
	if (!records)
		return Refuse("fixed-skin-record");
	recipe.constants.Pack(fixed, records->vertex);
	return true;
}

bool W3DLayerMeshDraw::Mesh_Draw(const DX8MeshDraw &draw)
{
	if (!draw.instanceMesh)
		Flush_Instances();
	if (!Active)
		return false;
	if (draw.insertSnapshot)
	{
		++SortedRanges;
		SortedTriangles += draw.primitiveCount;
	}
	const auto *caps = DX8Wrapper::Get_Current_Caps();
	if (caps && caps->Get_Vendor() == DX8Caps::VENDOR_3DFX && caps->Get_Device() == DX8Caps::DEVICE_3DFX_VOODOO_3)
		return Refuse("voodoo3");
	if (draw.programmablePixel)
		return Refuse("programmable-pixel");
	if (!draw.instanceMesh && !draw.bindings.vertex_buffers[0])
		return Refuse(draw.insertSnapshot ? "sorted-geometry" : "mesh-geometry");
	const bool strip = draw.topology == D3DPT_TRIANGLESTRIP;
	const unsigned indexCount = strip ? draw.primitiveCount + 2 : draw.primitiveCount * 3;
	const auto *vertexBuffer = draw.bindings.vertex_buffers[0];
	const unsigned fvf = draw.instanceMesh ? dynamic_fvf_type : vertexBuffer->FVF_Info().Get_FVF();
	const unsigned stride = draw.instanceMesh ? sizeof(VertexFormatXYZNDUV2) : vertexBuffer->FVF_Info().Get_FVF_Size();
	if (!stride)
		return Refuse("vertex-layout");
	const auto geometry = draw.instanceMesh ? std::nullopt : Resolve_Geometry(draw, indexCount, stride);
	if (!draw.instanceMesh && !geometry)
		return Refuse(draw.insertSnapshot ? "sorted-geometry" : "mesh-geometry");
	if (draw.effect)
	{
		Runs.Flush();
		return Draw_Sorted_Effect(draw, *geometry, indexCount, stride);
	}
	if (draw.instanceMesh)
		return Draw_Fixed_Instance(draw, indexCount, fvf, stride);
	static thread_local RetailShader::FixedDrawState fixed;
	fixed.points = false;
	fixed.textures = {};
	fixed.unboundTextures = 0;
	Fill_Fixed_State(draw, *this, fixed);
	FixedPipeline prepared;
	if (!Prepare_Fixed_Pipeline(draw, fixed, fvf, stride, prepared))
		return false;
	const auto &[pipeline, desc, textures, vertexInterface, pixelInterface, stencilReference] = prepared;

	static thread_local RetailShader::Constants vs;
	static thread_local RetailShader::Constants ps;
	vs.reset();
	RetailShader::ShaderLibrary::fixedConstants(fixed, false, vs, ps);
	if (draw.skinRound && !strip && !draw.insertSnapshot && !PreparingEffectBatch && !Wants_Picture())
	{
		auto &vertexBytes = UniformScratch[0];
		auto &pixelBytes = UniformScratch[1];
		vs.packInto(RetailShader::uniformLayout(*vertexInterface), vertexBytes);
		ps.packInto(RetailShader::uniformLayout(*pixelInterface), pixelBytes);
		const FixedInstanced &instanced = Fixed_Instanced(pipeline, desc, fixed, fvf);
		Render::MeshRunDraw run;
		run.state.pipeline = pipeline;
		run.state.instancedPipeline = instanced.pipeline;
		for (std::size_t slot = 0; slot < textures.size(); ++slot)
			run.state.textures[slot] = textures[slot];
		run.state.viewport = {float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height),
			viewport.MinZ, viewport.MaxZ};
		run.state.stencilReference = stencilReference;
		run.state.label = desc.label;
		run.vertexUniforms = vertexBytes;
		run.pixelUniforms = pixelBytes;
		if (Append_Skin_Run(draw, *geometry, indexCount, stride, instanced, run, vs))
		{
			++Submitted;
			return true;
		}
	}
	Runs.Flush();
	const auto vertexUniforms = Pack_Uniforms(Device, *vertexInterface, vs);
	const auto pixelUniforms = Pack_Uniforms(Device, *pixelInterface, ps);
	if (!vertexUniforms.buffer || !pixelUniforms.buffer)
		return Refuse("uniform-allocation");
	if (!Device.Set_Textures(Render::ShaderStage::Pixel, 0, textures.data(), static_cast<unsigned>(textures.size())))
		return Refuse("texture-binding");

	return Submit(draw, *geometry, indexCount, stride, pipeline, vertexUniforms, pixelUniforms, stencilReference);
}

const Render::StaticMesh *W3DLayerMeshDraw::Fixed_Static_Mesh(MeshModelClass &model, bool skinned, bool sorted)
{
	const auto lifetime = model.Static_Geometry_Lifetime();
	if (const auto found = FixedStaticMeshes.find(lifetime); found != FixedStaticMeshes.end())
		return found->second.second;
	W3DMeshGeometry geometry;
	if (!DX8MeshRendererClass::Pack_Mesh_Geometry(model, geometry, sorted) || model.Get_Vertex_Count() <= 0)
	{
		if (!skinned)
			FixedStaticMeshes.emplace(lifetime, std::pair{std::shared_ptr<const void>{}, nullptr});
		return nullptr;
	}
	const std::vector<std::uint32_t> indices(geometry.indices.begin(), geometry.indices.end());
	if (!skinned)
	{
		auto storage = std::make_shared<const std::uint8_t>(0);
		const auto *mesh = SkinMeshes.Find_Rigid(storage, std::as_bytes(std::span(geometry.vertices)), indices);
		if (mesh)
			FixedStaticMeshes.emplace(lifetime, std::pair{std::move(storage), mesh});
		return mesh;
	}
	const auto count = static_cast<std::size_t>(model.Get_Vertex_Count());
	const auto span = [count]<typename T>(const T *data) {
		return data ? std::span(data, count) : std::span<const T>{};
	};
	Render::SkinSource source;
	source.positions = span(model.Get_Vertex_Array());
	source.normals = span(model.Get_Vertex_Normal_Array());
	source.positions1 = span(model.Peek_Second_Skin_Positions());
	source.normals1 = span(model.Peek_Second_Skin_Normals());
	source.influences = span(model.Peek_Second_Skin_Influences());
	source.boneLinks = span(model.Get_Vertex_Bone_Links());
	auto geometrySkin = Render::Build_Skin_Geometry(source);
	if (!geometrySkin || source.normals.size() != count)
		return nullptr;
	const auto uv0 = span(model.Get_UV_Array_By_Index(0));
	const auto uv1 = span(model.Get_UV_Array_By_Index(1));
	const auto colors = span(model.Get_Color_Array(0, false));
	std::vector<VertexFormatXYZNDUV2> vertices(count);
	for (std::size_t i = 0; i < count; ++i)
	{
		auto &vertex = vertices[i];
		vertex.x = source.positions[i].X;
		vertex.y = source.positions[i].Y;
		vertex.z = source.positions[i].Z;
		vertex.nx = source.normals[i].X;
		vertex.ny = source.normals[i].Y;
		vertex.nz = source.normals[i].Z;
		vertex.diffuse = colors.empty() ? 0xffffffffu : colors[i];
		vertex.u1 = uv0.empty() ? 0.0f : uv0[i].X;
		vertex.v1 = uv0.empty() ? 0.0f : uv0[i].Y;
		vertex.u2 = uv1.empty() ? 0.0f : uv1[i].X;
		vertex.v2 = uv1.empty() ? 0.0f : uv1[i].Y;
	}
	auto skin = std::make_shared<const Render::SkinGeometry>(std::move(*geometrySkin));
	const Render::StaticMesh *mesh = SkinMeshes.Find_Detailed(skin, std::as_bytes(std::span(vertices)), indices);
	if (mesh)
		FixedStaticMeshes.emplace(lifetime, std::pair{std::move(skin), mesh});
	return mesh;
}

const W3DLayerMeshDraw::FixedInstanced &W3DLayerMeshDraw::Fixed_Instanced(Render::PipelineId plain,
	const Render::PipelineDesc &desc, const RetailShader::FixedDrawState &fixed, unsigned fvf, bool skinned, bool storage)
{
	const std::uint64_t lights = std::min<std::size_t>(fixed.lights.size(), RetailShader::fixedLightCount);
	auto [found, inserted] = FixedRuns.try_emplace(plain.value | lights << 32 | std::uint64_t{skinned} << 40 |
		std::uint64_t{storage} << 41);
	FixedInstanced &instanced = found->second;
	if (!inserted)
		return instanced;
	RetailShader::InstanceRegisters registers;
	registers.floats = RetailShader::fixedInstanceRegisters(fixed);
	registers.skinned = skinned;
	registers.storage = storage;
	std::string error;
	auto *library = W3DShaderLibrary::Get();
	const auto program = library ? library->fixedFor(fixed, false, error, registers) : std::nullopt;
	Render::VertexLayoutDesc layout;
	if (!program || !Render::Layout_From_Fvf(fvf, layout) || layout.attributeCount >= Render::MaxVertexAttributes ||
		layout.streamCount != 1)
	{
		Refuse("fixed-instanced-shader", error);
		return instanced;
	}
	if (skinned)
	{
		if (!Render::Add_Skin_Stream(layout))
		{
			Refuse("fixed-skin-layout");
			return instanced;
		}
	}
	else if (!storage)
	{
		layout.attributes[layout.attributeCount++] =
			{RetailShader::instanceIndexLocation, 1, 0, Render::AttributeFormat::UByte4};
		layout.streams[1].stride = 4;
		layout.streamCount = 2;
	}
	Render::PipelineDesc merged = desc;
	merged.vertexShader = Cache.Shader(Render::ShaderStage::Vertex, program->vertexKey, *program->vertex,
		"mesh vertex instanced", &error);
	merged.vertexLayout = Cache.Layout(layout);
	merged.label = "mesh fixed instanced";
	if (merged.vertexShader && merged.vertexLayout)
		instanced.pipeline = Cache.Pipeline(merged, &error);
	if (!instanced.pipeline)
	{
		Refuse("fixed-instanced-pipeline", error);
		return instanced;
	}
	const auto &shaderInterface = program->vertex->translation.shaderInterface;
	for (unsigned reg = 0; reg < shaderInterface.instanceRegisters.size(); ++reg)
		if (shaderInterface.instanceRegisters.test(reg))
			instanced.registers.push_back(reg);
	for (const auto &[first, last] : shaderInterface.instanceRanges())
		instanced.ranges.push_back({first, last - first + 1});
	return instanced;
}

bool W3DLayerMeshDraw::Append_Skin_Run(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount,
	unsigned stride, const FixedInstanced &instanced, Render::MeshRunDraw &run,
	const RetailShader::Constants &vertexConstants)
{
	const auto *twin = draw.model ? Buffers.Find_Mesh(*draw.model) : nullptr;
	if (!twin || !twin->indices || twin->vertices || geometry.indices.value != twin->indices.value ||
		geometry.firstIndex + indexCount > twin->indexData.size())
		return false;
	const std::uint32_t base = draw.bindings.index_base_offset;
	if (geometry.vertices.offset < base * stride)
		return false;
	auto &values = InstanceScratch[0];
	values.clear();
	for (const unsigned reg : instanced.registers)
		values.insert(values.end(), vertexConstants.c[reg], vertexConstants.c[reg] + 4);
	run.vertexInstanced = instanced.ranges;
	run.vertexInstance = values;
	const Render::MeshRunShared shared{{geometry.vertices.buffer, geometry.vertices.offset - base * stride}, stride, base,
		draw.minVertex, draw.vertexCount, std::span(twin->indexData).subspan(geometry.firstIndex, indexCount)};
	return Runs.Append_Shared(run, shared);
}

bool W3DLayerMeshDraw::Submit(const DX8MeshDraw &draw, const Geometry &geometry, unsigned indexCount, unsigned stride,
	Render::PipelineId pipeline, Render::UniformBinding vertexUniforms, Render::UniformBinding pixelUniforms,
	std::uint8_t stencilReference)
{
	Device.Set_Pipeline(pipeline);
	Device.Set_Viewport({float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height), viewport.MinZ, viewport.MaxZ});
	Device.Set_Scissor({static_cast<int>(viewport.X), static_cast<int>(viewport.Y),
		static_cast<std::uint32_t>(viewport.Width), static_cast<std::uint32_t>(viewport.Height)});
	Device.Set_Stencil_Reference(stencilReference);
	Device.Set_Vertex_Buffers(0, &geometry.vertices, 1);
	Device.Set_Index_Buffer(geometry.indices, geometry.indexOffset, Render::IndexFormat::UInt16);
	Device.Set_Uniforms(Render::ShaderStage::Vertex, vertexUniforms);
	Device.Set_Uniforms(Render::ShaderStage::Pixel, pixelUniforms);
	const Render::DrawIndexedArguments arguments{indexCount, geometry.firstIndex};
	if (draw.requireSubmission)
	{
		if (!Device.Try_Draw_Indexed(arguments))
			return Refuse(draw.effect ? "default-mesh-sorted-submit" : "fixed-mesh-submit");
	}
	else
		Device.Draw_Indexed(arguments);
	if (Reflection && !draw.transientVertices.empty() && Layer_Test_Logging_Enabled())
		std::fprintf(stderr, "TEST reflection-tree-draw frame=%u vertices=%u indices=%u\n",
			Frame, draw.vertexCount, indexCount);
	if (Wants_Picture() && draw.transientVertices.empty())
		Record_Audit(draw, geometry, indexCount, stride);
	if (draw.insertSnapshot)
	{
		++(draw.effect ? SortedEffectSubmitted : SortedFixedSubmitted);
		SortedTrianglesSubmitted += draw.primitiveCount;
	}
	++Submitted;
	return true;
}
