#include "W3DDevice/GameClient/W3DLayerMeshDraw.h"

#include "W3DDevice/GameClient/W3DLayerBuffers.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DShaderLibrary.h"
#include "WW3D2/RenderEffectLayouts.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/dx8indexbuffer.h"
#include "WW3D2/dx8vertexbuffer.h"
#include "WW3D2/meshmdl.h"

#undef interface
#include "RetailShader/ShaderLibrary.h"
#include "WW3D2/RetailPass.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string_view>
#include <thread>

namespace
{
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
		Copy_Matrix(tracked.textureTransforms[stage], fixed.texture[stage]);
	}
	Copy_Matrix(draw.bindings.world, fixed.world);
	Copy_Matrix(draw.bindings.view, fixed.view);
	Copy_Matrix(tracked.projection, fixed.projection);
	Copy_Color(tracked.material.Diffuse, fixed.material[0]);
	Copy_Color(tracked.material.Ambient, fixed.material[1]);
	Copy_Color(tracked.material.Specular, fixed.material[2]);
	Copy_Color(tracked.material.Emissive, fixed.material[3]);
	fixed.materialPower = tracked.material.Power;
	for (unsigned i = 0; i < std::size(draw.bindings.Lights); ++i)
		if (draw.bindings.LightEnable[i])
			fixed.lights.push_back(Fixed_Light(draw.bindings.Lights[i]));
	fixed.viewport[0] = float(tracked.viewport.X);
	fixed.viewport[1] = float(tracked.viewport.Y);
	fixed.viewport[2] = float(tracked.viewport.Width);
	fixed.viewport[3] = float(tracked.viewport.Height);
}

std::optional<RetailShader::PassState> Decode_Pass(const RetailShader::FixedDrawState &fixed)
{
#define STATE(name) {name, Effect_Operation(#name)}
	static const StateMapping mapping[] = {
		STATE(D3DRS_ZENABLE), STATE(D3DRS_ZWRITEENABLE), STATE(D3DRS_ZFUNC), STATE(D3DRS_FILLMODE),
		STATE(D3DRS_CULLMODE), STATE(D3DRS_SRCBLEND), STATE(D3DRS_DESTBLEND), STATE(D3DRS_ALPHABLENDENABLE),
		STATE(D3DRS_BLENDOP), STATE(D3DRS_COLORWRITEENABLE), STATE(D3DRS_STENCILENABLE), STATE(D3DRS_STENCILFAIL),
		STATE(D3DRS_STENCILZFAIL), STATE(D3DRS_STENCILPASS), STATE(D3DRS_STENCILFUNC), STATE(D3DRS_STENCILREF),
		STATE(D3DRS_STENCILMASK), STATE(D3DRS_STENCILWRITEMASK)
	};
#undef STATE
	RetailShader::PassRecord record;
	for (const StateMapping &entry : mapping)
	{
		if (entry.operation == RetailShader::effectStateCount)
			return std::nullopt;
		RetailShader::StateInput input;
		input.operation = entry.operation;
		if (!RetailShader::applyState(record, input, fixed.render[entry.state]))
			return std::nullopt;
	}
	return std::move(record.state);
}

std::optional<Render::SamplerDesc> Decode_Sampler(const RetailShader::FixedDrawState &fixed, unsigned stage)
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
	RetailShader::PassRecord record;
	for (const StateMapping &entry : mapping)
	{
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
	const auto bytes = constants.pack(layout);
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

W3DLayerMeshDraw::W3DLayerMeshDraw(Render::Device &device, W3DLayerBuffers &buffers, W3DLayerTextures &textures)
	: Device(device), Buffers(buffers), Textures(textures),
	  Pipelines([&device](const Render::PipelineDesc &desc, std::string *error) { return device.Create_Pipeline(desc, error); })
{
	if (const char *frame = std::getenv("GENERALSX_TEST_LAYER_MESH_ROWS"))
	{
		char *end = nullptr;
		AuditFrame = static_cast<unsigned>(std::strtoul(frame, &end, 10));
		Audit = end != frame && *end == '\0';
	}
	DX8Wrapper::Set_Mesh_Draw_Observer(this);
}

W3DLayerMeshDraw::~W3DLayerMeshDraw()
{
	DX8Wrapper::Set_Mesh_Draw_Observer(nullptr);
}

void W3DLayerMeshDraw::Begin(const Render::TargetFormats &formats, unsigned frame)
{
	Targets = formats;
	Frame = frame;
	Active = true;
}

void W3DLayerMeshDraw::End(unsigned frame)
{
	Active = false;
	if (Audit && frame == AuditFrame)
	{
		for (auto &row : AuditRows)
		{
			row.vertexReadback = Device.Read_Buffer(row.vertices, row.vertexOffset, static_cast<unsigned>(row.vertexBytes.size()));
			row.indexReadback = Device.Read_Buffer(row.indices, row.indexOffset, static_cast<unsigned>(row.indexBytes.size()));
		}
	}
	std::fprintf(stderr, "TEST layer-mesh-draws frame=%u submitted=%u\n", frame, Submitted);
	for (const auto &[reason, count] : Refusals)
		std::fprintf(stderr, "TEST layer-mesh-refusals frame=%u reason=%s count=%u\n", frame, reason.c_str(), count);
	Submitted = 0;
	Refusals.clear();
}

void W3DLayerMeshDraw::Record_Audit(const DX8MeshDraw &draw, const Render::VertexBufferBinding &vertices,
	Render::BufferId indices, unsigned firstIndex, unsigned indexCount, unsigned stride, unsigned firstVertex)
{
	AuditRow row;
	row.model = draw.model.Get_Name();
	row.vertices = vertices.buffer;
	row.indices = indices;
	row.vertexOffset = vertices.offset + (draw.minVertex - firstVertex) * stride;
	row.indexOffset = firstIndex * sizeof(std::uint16_t);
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
		word = static_cast<std::uint16_t>(word - firstVertex);
		std::memcpy(bytes, &word, sizeof(word));
	}
	row.stateEqual = Known_State_Equals_Device(draw.states);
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

void W3DLayerMeshDraw::Refuse(const char *reason, const std::string &detail)
{
	auto &count = Refusals[reason];
	if (count++ == 0 && !detail.empty())
		std::fprintf(stderr, "TEST layer-mesh-refusal-detail reason=%s detail=%s\n", reason, detail.c_str());
}

Render::VertexLayoutId W3DLayerMeshDraw::Layout(unsigned fvf)
{
	auto [found, inserted] = Layouts.try_emplace(fvf);
	if (inserted)
	{
		Render::VertexLayoutDesc desc;
		if (Render::Layout_From_Fvf(fvf, desc))
			found->second = Device.Create_Vertex_Layout(desc);
	}
	return found->second;
}

Render::ShaderId W3DLayerMeshDraw::Shader(Render::ShaderStage stage, std::uint64_t key,
	const RetailShader::Translation &source, std::string &error)
{
	auto [found, inserted] = Shaders.try_emplace({stage, key});
	if (inserted)
	{
		const auto layout = RetailShader::uniformLayout(source.interface);
		Render::ShaderDesc desc;
		desc.stage = stage;
		desc.spirv = source.spirv.data();
		desc.spirvWords = source.spirv.size();
		desc.entryPoint = source.entry.c_str();
		desc.floatRegisters = layout.floatRegisters;
		desc.intRegisters = layout.intRegisters;
		desc.boolRegisters = layout.boolRegisters;
		desc.textureSlotMask = RetailShader::textureSlotMask(source.interface);
		desc.sourceHash = key;
		desc.label = stage == Render::ShaderStage::Vertex ? "mesh fixed vertex" : "mesh fixed pixel";
		found->second = Device.Create_Shader(desc, &error);
	}
	return found->second;
}

void W3DLayerMeshDraw::Mesh_Draw(const DX8MeshDraw &draw)
{
	if (!Active)
		return;
	const auto *caps = DX8Wrapper::Get_Current_Caps();
	if (caps && caps->Get_Vendor() == DX8Caps::VENDOR_3DFX && caps->Get_Device() == DX8Caps::DEVICE_3DFX_VOODOO_3)
		return Refuse("voodoo3");
	if (draw.programmablePixel)
		return Refuse("programmable-pixel");
	const auto *twin = Buffers.Find_Mesh(draw.model);
	if (!twin || !twin->indices || !draw.bindings.vertex_buffers[0])
		return Refuse("mesh-geometry");
	const auto &registration = twin->registration;
	const bool strip = draw.topology == D3DPT_TRIANGLESTRIP;
	const unsigned indexCount = strip ? draw.primitiveCount + 2 : draw.primitiveCount * 3;
	const unsigned firstIndex = draw.firstIndex - registration.firstIndex;
	if (draw.firstIndex < registration.firstIndex || firstIndex > registration.indexCount ||
		indexCount > registration.indexCount - firstIndex)
		return Refuse("index-range");
	const auto &fvfInfo = draw.bindings.vertex_buffers[0]->FVF_Info();
	const unsigned fvf = fvfInfo.Get_FVF();
	const unsigned stride = fvfInfo.Get_FVF_Size();
	std::string error;
	std::uint32_t fixedStride = 0;
	auto elements = RetailShader::fvfElements(fvf, fixedStride, error);
	const auto layout = Layout(fvf);
	if (!elements || !layout || fixedStride != stride)
		return Refuse("vertex-layout", error);

	Render::VertexBufferBinding vertices{twin->vertices, 0};
	unsigned firstVertex = registration.firstVertex;
	if (!vertices.buffer)
	{
		const auto *span = Buffers.Find_Dynamic_Vertex_Write(draw.bindings.vertex_buffers[0], draw.bindings.vba_offset);
		const unsigned lastVertex = draw.bindings.index_base_offset + draw.minVertex + draw.vertexCount;
		if (!span || !span->allocation || lastVertex > span->bytes / stride)
			return Refuse("skin-stream");
		vertices = {span->allocation.buffer, span->allocation.offset + draw.bindings.index_base_offset * stride};
		firstVertex = 0;
	}
	if (draw.minVertex < firstVertex ||
		draw.minVertex - firstVertex + draw.vertexCount > static_cast<unsigned>(draw.model.Get_Vertex_Count()))
		return Refuse("vertex-range");

	RetailShader::FixedDrawState fixed;
	Fill_Fixed_State(draw, *this, fixed);
	fixed.elements = std::move(*elements);
	if (!viewport.Width || !viewport.Height)
		return Refuse("viewport");
	if (!fixed.render[D3DRS_CLIPPING] || fixed.render[D3DRS_CLIPPLANEENABLE] || fixed.render[D3DRS_ZBIAS])
		return Refuse("clipping-or-depth-bias");
	for (unsigned stage = 0; stage < RetailShader::fixedStageCount; ++stage)
		if (const auto *mirror = Textures.Find(draw.textures[stage]))
			fixed.textures[stage] = Fixed_Texture_Kind(mirror->plan.desc.kind);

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
	for (const auto &use : pixelShader.interface.textures)
	{
		const unsigned slot = use.slot;
		if (slot >= textures.size() || !draw.textures[slot])
			return Refuse("texture-source");
		const auto sampler = Decode_Sampler(fixed, slot);
		if (!sampler)
			return Refuse("sampler-state");
		textures[slot] = {Textures.Bind(draw.textures[slot]), Device.Create_Sampler(*sampler)};
		if (!textures[slot].texture || !textures[slot].sampler)
			return Refuse("texture-or-sampler");
	}

	Render::PipelineDesc base;
	base.vertexShader = Shader(Render::ShaderStage::Vertex, program->vertexKey, vertexShader, error);
	if (!base.vertexShader)
		return Refuse("vertex-shader", error);
	base.pixelShader = Shader(Render::ShaderStage::Pixel, program->pixelKey, pixelShader, error);
	if (!base.pixelShader)
		return Refuse("pixel-shader", error);
	base.vertexLayout = layout;
	base.targets = Targets;
	base.topology = strip ? Render::Topology::TriangleStrip : Render::Topology::TriangleList;
	base.label = "mesh fixed";
	std::vector<RetailPass::Issue> issues;
	const auto desc = RetailPass::pipelineFor(*state, base, &issues);
	if (!issues.empty())
		return Refuse("pipeline-state", issues.front().reason);
	const auto pipeline = Pipelines.Get(desc, &error);
	if (!pipeline)
		return Refuse("pipeline", error);

	RetailShader::Constants vs;
	RetailShader::Constants ps;
	RetailShader::ShaderLibrary::fixedConstants(fixed, false, vs, ps);
	const auto vertexUniforms = Pack_Uniforms(Device, vertexShader.interface, vs);
	const auto pixelUniforms = Pack_Uniforms(Device, pixelShader.interface, ps);
	if (!vertexUniforms.buffer || !pixelUniforms.buffer)
		return Refuse("uniform-allocation");
	if (!Device.Set_Textures(Render::ShaderStage::Pixel, 0, textures.data(), static_cast<unsigned>(textures.size())))
		return Refuse("texture-binding");

	Device.Set_Pipeline(pipeline);
	Device.Set_Viewport({float(viewport.X), float(viewport.Y), float(viewport.Width), float(viewport.Height), viewport.MinZ, viewport.MaxZ});
	Device.Set_Scissor({static_cast<int>(viewport.X), static_cast<int>(viewport.Y),
		static_cast<std::uint32_t>(viewport.Width), static_cast<std::uint32_t>(viewport.Height)});
	Device.Set_Stencil_Reference(state->stencilReference.value_or(0));
	Device.Set_Vertex_Buffers(0, &vertices, 1);
	Device.Set_Index_Buffer(twin->indices, 0, Render::IndexFormat::UInt16);
	Device.Set_Uniforms(Render::ShaderStage::Vertex, vertexUniforms);
	Device.Set_Uniforms(Render::ShaderStage::Pixel, pixelUniforms);
	Device.Draw_Indexed({indexCount, firstIndex});
	if (Audit && Frame == AuditFrame)
		Record_Audit(draw, vertices, twin->indices, firstIndex, indexCount, stride, firstVertex);
	++Submitted;
}
