#include "FixedDxvkBridge.h"

#include "d3d9/d3d9_fixed_function.cpp"

#include <cstring>
#include <exception>

namespace ShaderTrial
{
namespace
{

constexpr uint32_t usagePositionT = 9;

bool hasElement(const RetailShader::FixedDrawState &state, uint32_t usage, uint32_t index)
{
	for (const auto &element : state.elements)
		if (element.usage == usage && element.index == index)
			return true;
	return false;
}

uint32_t declTypeCount(uint32_t type)
{
	return type == RetailShader::DeclType::Color ? 4 : type + 1;
}

dxvk::Matrix4 matrix(const float (&m)[4][4])
{
	return dxvk::Matrix4(m);
}

uint32_t argumentMask(uint32_t operation)
{
	switch (operation)
	{
		case D3DTOP_DISABLE: return 0b000u;
		case D3DTOP_SELECTARG1:
		case D3DTOP_PREMODULATE: return 0b010u;
		case D3DTOP_SELECTARG2: return 0b100u;
		case D3DTOP_MULTIPLYADD:
		case D3DTOP_LERP: return 0b111u;
		default: return 0b110u;
	}
}

uint32_t textureType(RetailShader::TextureKind kind)
{
	switch (kind)
	{
		case RetailShader::TextureKind::Volume: return D3DRTYPE_VOLUMETEXTURE - D3DRTYPE_TEXTURE;
		case RetailShader::TextureKind::Cube: return D3DRTYPE_CUBETEXTURE - D3DRTYPE_TEXTURE;
		default: return 0;
	}
}

dxvk::D3D9FFShaderKeyVS vertexKey(const RetailShader::FixedDrawState &state)
{
	const auto &rs = state.render;
	dxvk::D3D9FFShaderKeyVS key;
	auto &contents = key.Data.Contents;
	contents.HasPositionT = hasElement(state, usagePositionT, 0);
	contents.HasColor0 = hasElement(state, D3DDECLUSAGE_COLOR, 0);
	contents.HasColor1 = hasElement(state, D3DDECLUSAGE_COLOR, 1);
	contents.HasPointSize = hasElement(state, D3DDECLUSAGE_PSIZE, 0);
	contents.HasFog = hasElement(state, D3DDECLUSAGE_FOG, 0);
	const bool lighting = rs[D3DRS_LIGHTING] != 0 && !contents.HasPositionT;
	const bool colorVertex = rs[D3DRS_COLORVERTEX] != 0;
	const uint32_t mask = lighting && colorVertex ?
		(contents.HasColor0 ? D3DMCS_COLOR1 : D3DMCS_MATERIAL) | (contents.HasColor1 ? D3DMCS_COLOR2 : D3DMCS_MATERIAL) : 0;
	contents.UseLighting = lighting;
	contents.NormalizeNormals = rs[D3DRS_NORMALIZENORMALS];
	contents.LocalViewer = rs[D3DRS_LOCALVIEWER] && lighting;
	contents.RangeFog = rs[D3DRS_RANGEFOGENABLE];
	contents.DiffuseSource = rs[D3DRS_DIFFUSEMATERIALSOURCE] & mask;
	contents.AmbientSource = rs[D3DRS_AMBIENTMATERIALSOURCE] & mask;
	contents.SpecularSource = rs[D3DRS_SPECULARMATERIALSOURCE] & mask;
	contents.EmissiveSource = rs[D3DRS_EMISSIVEMATERIALSOURCE] & mask;
	contents.LightCount = lighting ? static_cast<uint32_t>(state.lights.size()) : 0;
	for (uint32_t i = 0; i < RetailShader::fixedStageCount; ++i)
	{
		const uint32_t ttff = state.stage[i][D3DTSS_TEXTURETRANSFORMFLAGS];
		const uint32_t index = state.stage[i][D3DTSS_TEXCOORDINDEX];
		contents.TransformFlags |= ((ttff & ~D3DTTFF_PROJECTED) & 0b111) << (i * 3);
		contents.TexcoordFlags |= ((index & dxvk::TCIMask) >> dxvk::TCIOffset) << (i * 3);
		contents.TexcoordIndices |= (index & 0b111) << (i * 3);
		contents.Projected |= ((ttff & D3DTTFF_PROJECTED) == D3DTTFF_PROJECTED) << i;
	}
	for (const auto &element : state.elements)
		if (element.usage == D3DDECLUSAGE_TEXCOORD)
			contents.TexcoordDeclMask |= declTypeCount(element.type) << (element.index * 3);
	return key;
}

dxvk::D3D9FFShaderKeyFS pixelKey(const RetailShader::FixedDrawState &state)
{
	dxvk::D3D9FFShaderKeyFS key;
	uint32_t idx;
	for (idx = 0; idx < dxvk::caps::TextureStageCount; ++idx)
	{
		auto &stage = key.Stages[idx].Contents;
		const auto &data = state.stage[idx];
		if (data[D3DTSS_COLOROP] == D3DTOP_DISABLE)
			break;
		stage.TextureBound = 1;
		stage.ColorOp = data[D3DTSS_COLOROP];
		stage.AlphaOp = data[D3DTSS_ALPHAOP];
		stage.ColorArg0 = data[D3DTSS_COLORARG0];
		stage.ColorArg1 = data[D3DTSS_COLORARG1];
		stage.ColorArg2 = data[D3DTSS_COLORARG2];
		stage.AlphaArg0 = data[D3DTSS_ALPHAARG0];
		stage.AlphaArg1 = data[D3DTSS_ALPHAARG1];
		stage.AlphaArg2 = data[D3DTSS_ALPHAARG2];
		stage.Type = textureType(state.textures[idx]);
		stage.ResultIsTemp = data[D3DTSS_RESULTARG] == D3DTA_TEMP;
		const uint32_t ttff = data[D3DTSS_TEXTURETRANSFORMFLAGS];
		stage.Projected = (ttff & D3DTTFF_PROJECTED) ? 1 : 0;
		stage.ProjectedCount = (ttff & D3DTTFF_PROJECTED) ? (ttff & ~D3DTTFF_PROJECTED) : 0;
		stage.SampleDref = 0;
	}
	auto &stage0 = key.Stages[0].Contents;
	if (stage0.ResultIsTemp && stage0.ColorOp != D3DTOP_DISABLE && stage0.AlphaOp == D3DTOP_DISABLE)
	{
		stage0.AlphaOp = D3DTOP_SELECTARG1;
		stage0.AlphaArg1 = D3DTA_DIFFUSE;
	}
	stage0.GlobalSpecularEnable = state.render[D3DRS_SPECULARENABLE];
	if (idx >= 1)
		key.Stages[idx - 1].Contents.ResultIsTemp = false;
	return key;
}

template <typename Value>
std::vector<uint8_t> bytesOf(const Value &value)
{
	std::vector<uint8_t> bytes(sizeof(Value));
	std::memcpy(bytes.data(), &value, sizeof(Value));
	return bytes;
}

D3DLIGHT9 d3dLight(const RetailShader::FixedLightState &light)
{
	D3DLIGHT9 out{};
	out.Type = static_cast<D3DLIGHTTYPE>(light.type);
	out.Diffuse = {light.diffuse[0], light.diffuse[1], light.diffuse[2], light.diffuse[3]};
	out.Specular = {light.specular[0], light.specular[1], light.specular[2], light.specular[3]};
	out.Ambient = {light.ambient[0], light.ambient[1], light.ambient[2], light.ambient[3]};
	out.Position = {light.position[0], light.position[1], light.position[2]};
	out.Direction = {light.direction[0], light.direction[1], light.direction[2]};
	out.Range = light.range;
	out.Falloff = light.falloff;
	out.Attenuation0 = light.attenuation[0];
	out.Attenuation1 = light.attenuation[1];
	out.Attenuation2 = light.attenuation[2];
	out.Theta = light.theta;
	out.Phi = light.phi;
	return out;
}

std::vector<uint8_t> vertexData(const RetailShader::FixedDrawState &state)
{
	std::vector<uint8_t> bytes(sizeof(dxvk::D3D9FixedFunctionVS), 0);
	auto *data = reinterpret_cast<dxvk::D3D9FixedFunctionVS *>(bytes.data());
	const auto view = matrix(state.view);
	const auto worldView = view * matrix(state.world);
	data->WorldView = worldView;
	data->NormalMatrix = dxvk::inverse(worldView);
	data->InverseView = dxvk::transpose(dxvk::inverse(view));
	data->Projection = matrix(state.projection);
	for (uint32_t i = 0; i < data->TexcoordMatrices.size(); ++i)
		data->TexcoordMatrices[i] = matrix(state.texture[i]);
	const float width = state.viewport[2], height = state.viewport[3];
	const bool zTest = state.render[D3DRS_ZENABLE] != 0;
	data->ViewportInfo.inverseExtent = dxvk::Vector4(2.0f / width, -2.0f / height, zTest ? 1.0f : 0.0f, 1.0f);
	data->ViewportInfo.inverseOffset = dxvk::Vector4(-state.viewport[0], -state.viewport[1], 0.0f, 0.0f) *
		data->ViewportInfo.inverseExtent + dxvk::Vector4(-1.0f, 1.0f, 0.0f, 0.0f);
	dxvk::DecodeD3DCOLOR(static_cast<D3DCOLOR>(state.render[D3DRS_AMBIENT]), data->GlobalAmbient.data);
	for (size_t i = 0; i < state.lights.size() && i < data->Lights.size(); ++i)
		new (&data->Lights[i]) dxvk::D3D9Light(d3dLight(state.lights[i]), view);
	auto &material = data->Material;
	material.Diffuse = {state.material[0][0], state.material[0][1], state.material[0][2], state.material[0][3]};
	material.Ambient = {state.material[1][0], state.material[1][1], state.material[1][2], state.material[1][3]};
	material.Specular = {state.material[2][0], state.material[2][1], state.material[2][2], state.material[2][3]};
	material.Emissive = {state.material[3][0], state.material[3][1], state.material[3][2], state.material[3][3]};
	material.Power = state.materialPower;
	return bytes;
}

std::vector<uint8_t> sharedPixelData(const RetailShader::FixedDrawState &state)
{
	dxvk::D3D9SharedPS shared{};
	for (uint32_t i = 0; i < RetailShader::fixedStageCount; ++i)
	{
		auto &stage = shared.Stages[i];
		const auto &data = state.stage[i];
		stage.BumpEnvMat[0][0] = std::bit_cast<float>(data[D3DTSS_BUMPENVMAT00]);
		stage.BumpEnvMat[0][1] = std::bit_cast<float>(data[D3DTSS_BUMPENVMAT01]);
		stage.BumpEnvMat[1][0] = std::bit_cast<float>(data[D3DTSS_BUMPENVMAT10]);
		stage.BumpEnvMat[1][1] = std::bit_cast<float>(data[D3DTSS_BUMPENVMAT11]);
		stage.BumpEnvLScale = std::bit_cast<float>(data[D3DTSS_BUMPENVLSCALE]);
		stage.BumpEnvLOffset = std::bit_cast<float>(data[D3DTSS_BUMPENVLOFFSET]);
	}
	return bytesOf(shared);
}

std::vector<uint8_t> renderStateData(const RetailShader::FixedDrawState &state)
{
	const auto &rs = state.render;
	dxvk::D3D9RenderStateInfo info;
	dxvk::Vector4 color;
	dxvk::DecodeD3DCOLOR(static_cast<D3DCOLOR>(rs[D3DRS_FOGCOLOR]), color.data);
	info.fogColor = {color.x, color.y, color.z};
	const float start = std::bit_cast<float>(rs[D3DRS_FOGSTART]);
	const float end = std::bit_cast<float>(rs[D3DRS_FOGEND]);
	info.fogScale = end == start ? 0.0f : 1.0f / (end - start);
	info.fogEnd = end;
	info.fogDensity = std::bit_cast<float>(rs[D3DRS_FOGDENSITY]);
	info.alphaRef = rs[D3DRS_ALPHAREF] & 0xff;
	return bytesOf(info);
}

std::vector<uint8_t> specData(const RetailShader::FixedDrawState &state)
{
	const auto &rs = state.render;
	dxvk::D3D9SpecializationInfo spec;
	const bool alphaTest = rs[D3DRS_ALPHATESTENABLE] != 0;
	spec.set<dxvk::SpecAlphaCompareOp>(alphaTest ? dxvk::DecodeCompareOp(static_cast<D3DCMPFUNC>(rs[D3DRS_ALPHAFUNC])) :
		VK_COMPARE_OP_ALWAYS);
	const bool fog = rs[D3DRS_FOGENABLE] != 0;
	const bool pixelFog = fog && rs[D3DRS_FOGTABLEMODE] != D3DFOG_NONE;
	const bool vertexFog = fog && !pixelFog && rs[D3DRS_FOGVERTEXMODE] != D3DFOG_NONE;
	spec.set<dxvk::SpecFogEnabled>(fog);
	spec.set<dxvk::SpecVertexFogMode>(vertexFog ? rs[D3DRS_FOGVERTEXMODE] : D3DFOG_NONE);
	spec.set<dxvk::SpecPixelFogMode>(pixelFog ? rs[D3DRS_FOGTABLEMODE] : D3DFOG_NONE);
	std::vector<uint8_t> bytes(dxvk::D3D9SpecializationInfo::UBOSize, 0);
	std::memcpy(bytes.data(), spec.data.data(), bytes.size());
	return bytes;
}

std::vector<uint32_t> spirvOf(const dxvk::Rc<dxvk::DxvkShader> &shader)
{
	const auto code = shader->getRawCode();
	return std::vector<uint32_t>(code.data(), code.data() + code.dwords());
}

uint32_t constantSlot(bool pixel, uint32_t index)
{
	return dxvk::computeResourceSlotId(pixel ? dxvk::DxsoProgramType::PixelShader : dxvk::DxsoProgramType::VertexShader,
		dxvk::DxsoBindingType::ConstantBuffer, index);
}

}

std::optional<FixedDxvkProgram> fixedDxvkProgram(const RetailShader::FixedDrawState &state, std::string &error)
{
	try
	{
		dxvk::D3D9Options d3d9Options(nullptr, dxvk::Config());
		d3d9Options.invariantPosition = true;
		d3d9Options.forceSampleRateShading = false;
		d3d9Options.drefScaling = 0;
		const dxvk::D3D9FixedFunctionOptions options(&d3d9Options);
		dxvk::D3D9FFShaderCompiler vertex(nullptr, vertexKey(state), "trial-ff-vs", options);
		dxvk::D3D9FFShaderCompiler pixel(nullptr, pixelKey(state), "trial-ff-ps", options);
		FixedDxvkProgram program;
		const auto vertexShader = vertex.compile();
		const auto pixelShader = pixel.compile();
		program.vertexSpirv = spirvOf(vertexShader);
		program.pixelSpirv = spirvOf(pixelShader);
		program.vertexOutputMask = vertexShader->info().outputMask;
		program.pixelInputMask = pixelShader->info().inputMask;
		const auto inputs = vertex.isgn();
		for (uint32_t i = 0; i < inputs.elemCount; ++i)
		{
			const auto &element = inputs.elems[i];
			if (element.slot == i)
				program.inputs.push_back({element.slot, static_cast<uint32_t>(element.semantic.usage), element.semantic.usageIndex});
		}
		if (hasElement(state, usagePositionT, 0))
			for (auto &input : program.inputs)
				if (input.usage == D3DDECLUSAGE_POSITION && input.index == 0)
					input.usage = usagePositionT;
		program.buffers.push_back({true, false, constantSlot(false, dxvk::DxsoConstantBuffers::VSFixedFunction), vertexData(state)});
		dxvk::D3D9FixedFunctionPS pixelConstants{};
		dxvk::DecodeD3DCOLOR(static_cast<D3DCOLOR>(state.render[D3DRS_TEXTUREFACTOR]), pixelConstants.textureFactor.data);
		program.buffers.push_back({false, true, constantSlot(true, dxvk::DxsoConstantBuffers::PSFixedFunction),
			bytesOf(pixelConstants)});
		program.buffers.push_back({false, true, constantSlot(true, dxvk::DxsoConstantBuffers::PSShared), sharedPixelData(state)});
		program.buffers.push_back({true, true, dxvk::getSpecConstantBufferSlot(), specData(state)});
		program.push = renderStateData(state);
		return program;
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

uint32_t fixedDxvkImageSlot(uint32_t stage)
{
	return dxvk::computeResourceSlotId(dxvk::DxsoProgramType::PixelShader, dxvk::DxsoBindingType::Image, stage);
}

}
