#include "RetailShader/EffectState.h"

#include <bit>
#include <cstring>

namespace RetailShader
{
namespace
{

constexpr StateInfo stateTable[effectStateCount] = {
	{StateClass::Render, "D3DRS_ZENABLE"},
	{StateClass::Render, "D3DRS_FILLMODE"},
	{StateClass::Render, "D3DRS_SHADEMODE"},
	{StateClass::Render, "D3DRS_ZWRITEENABLE"},
	{StateClass::Render, "D3DRS_ALPHATESTENABLE"},
	{StateClass::Render, "D3DRS_LASTPIXEL"},
	{StateClass::Render, "D3DRS_SRCBLEND"},
	{StateClass::Render, "D3DRS_DESTBLEND"},
	{StateClass::Render, "D3DRS_CULLMODE"},
	{StateClass::Render, "D3DRS_ZFUNC"},
	{StateClass::Render, "D3DRS_ALPHAREF"},
	{StateClass::Render, "D3DRS_ALPHAFUNC"},
	{StateClass::Render, "D3DRS_DITHERENABLE"},
	{StateClass::Render, "D3DRS_ALPHABLENDENABLE"},
	{StateClass::Render, "D3DRS_FOGENABLE"},
	{StateClass::Render, "D3DRS_SPECULARENABLE"},
	{StateClass::Render, "D3DRS_FOGCOLOR"},
	{StateClass::Render, "D3DRS_FOGTABLEMODE"},
	{StateClass::Render, "D3DRS_FOGSTART"},
	{StateClass::Render, "D3DRS_FOGEND"},
	{StateClass::Render, "D3DRS_FOGDENSITY"},
	{StateClass::Render, "D3DRS_RANGEFOGENABLE"},
	{StateClass::Render, "D3DRS_STENCILENABLE"},
	{StateClass::Render, "D3DRS_STENCILFAIL"},
	{StateClass::Render, "D3DRS_STENCILZFAIL"},
	{StateClass::Render, "D3DRS_STENCILPASS"},
	{StateClass::Render, "D3DRS_STENCILFUNC"},
	{StateClass::Render, "D3DRS_STENCILREF"},
	{StateClass::Render, "D3DRS_STENCILMASK"},
	{StateClass::Render, "D3DRS_STENCILWRITEMASK"},
	{StateClass::Render, "D3DRS_TEXTUREFACTOR"},
	{StateClass::Render, "D3DRS_WRAP0"},
	{StateClass::Render, "D3DRS_WRAP1"},
	{StateClass::Render, "D3DRS_WRAP2"},
	{StateClass::Render, "D3DRS_WRAP3"},
	{StateClass::Render, "D3DRS_WRAP4"},
	{StateClass::Render, "D3DRS_WRAP5"},
	{StateClass::Render, "D3DRS_WRAP6"},
	{StateClass::Render, "D3DRS_WRAP7"},
	{StateClass::Render, "D3DRS_WRAP8"},
	{StateClass::Render, "D3DRS_WRAP9"},
	{StateClass::Render, "D3DRS_WRAP10"},
	{StateClass::Render, "D3DRS_WRAP11"},
	{StateClass::Render, "D3DRS_WRAP12"},
	{StateClass::Render, "D3DRS_WRAP13"},
	{StateClass::Render, "D3DRS_WRAP14"},
	{StateClass::Render, "D3DRS_WRAP15"},
	{StateClass::Render, "D3DRS_CLIPPING"},
	{StateClass::Render, "D3DRS_LIGHTING"},
	{StateClass::Render, "D3DRS_AMBIENT"},
	{StateClass::Render, "D3DRS_FOGVERTEXMODE"},
	{StateClass::Render, "D3DRS_COLORVERTEX"},
	{StateClass::Render, "D3DRS_LOCALVIEWER"},
	{StateClass::Render, "D3DRS_NORMALIZENORMALS"},
	{StateClass::Render, "D3DRS_DIFFUSEMATERIALSOURCE"},
	{StateClass::Render, "D3DRS_SPECULARMATERIALSOURCE"},
	{StateClass::Render, "D3DRS_AMBIENTMATERIALSOURCE"},
	{StateClass::Render, "D3DRS_EMISSIVEMATERIALSOURCE"},
	{StateClass::Render, "D3DRS_VERTEXBLEND"},
	{StateClass::Render, "D3DRS_CLIPPLANEENABLE"},
	{StateClass::Render, "D3DRS_POINTSIZE"},
	{StateClass::Render, "D3DRS_POINTSIZE_MIN"},
	{StateClass::Render, "D3DRS_POINTSIZE_MAX"},
	{StateClass::Render, "D3DRS_POINTSPRITEENABLE"},
	{StateClass::Render, "D3DRS_POINTSCALEENABLE"},
	{StateClass::Render, "D3DRS_POINTSCALE_A"},
	{StateClass::Render, "D3DRS_POINTSCALE_B"},
	{StateClass::Render, "D3DRS_POINTSCALE_C"},
	{StateClass::Render, "D3DRS_MULTISAMPLEANTIALIAS"},
	{StateClass::Render, "D3DRS_MULTISAMPLEMASK"},
	{StateClass::Render, "D3DRS_PATCHEDGESTYLE"},
	{StateClass::Render, "D3DRS_DEBUGMONITORTOKEN"},
	{StateClass::Render, "D3DRS_INDEXEDVERTEXBLENDENABLE"},
	{StateClass::Render, "D3DRS_COLORWRITEENABLE"},
	{StateClass::Render, "D3DRS_TWEENFACTOR"},
	{StateClass::Render, "D3DRS_BLENDOP"},
	{StateClass::Render, "D3DRS_POSITIONDEGREE"},
	{StateClass::Render, "D3DRS_NORMALDEGREE"},
	{StateClass::Render, "D3DRS_SCISSORTESTENABLE"},
	{StateClass::Render, "D3DRS_SLOPESCALEDEPTHBIAS"},
	{StateClass::Render, "D3DRS_ANTIALIASEDLINEENABLE"},
	{StateClass::Render, "D3DRS_MINTESSELLATIONLEVEL"},
	{StateClass::Render, "D3DRS_MAXTESSELLATIONLEVEL"},
	{StateClass::Render, "D3DRS_ADAPTIVETESS_X"},
	{StateClass::Render, "D3DRS_ADAPTIVETESS_Y"},
	{StateClass::Render, "D3DRS_ADAPTIVETESS_Z"},
	{StateClass::Render, "D3DRS_ADAPTIVETESS_W"},
	{StateClass::Render, "D3DRS_ENABLEADAPTIVETESSELLATION"},
	{StateClass::Render, "D3DRS_TWOSIDEDSTENCILMODE"},
	{StateClass::Render, "D3DRS_CCW_STENCILFAIL"},
	{StateClass::Render, "D3DRS_CCW_STENCILZFAIL"},
	{StateClass::Render, "D3DRS_CCW_STENCILPASS"},
	{StateClass::Render, "D3DRS_CCW_STENCILFUNC"},
	{StateClass::Render, "D3DRS_COLORWRITEENABLE1"},
	{StateClass::Render, "D3DRS_COLORWRITEENABLE2"},
	{StateClass::Render, "D3DRS_COLORWRITEENABLE3"},
	{StateClass::Render, "D3DRS_BLENDFACTOR"},
	{StateClass::Render, "D3DRS_SRGBWRITEENABLE"},
	{StateClass::Render, "D3DRS_DEPTHBIAS"},
	{StateClass::Render, "D3DRS_SEPARATEALPHABLENDENABLE"},
	{StateClass::Render, "D3DRS_SRCBLENDALPHA"},
	{StateClass::Render, "D3DRS_DESTBLENDALPHA"},
	{StateClass::Render, "D3DRS_BLENDOPALPHA"},
	{StateClass::TextureStage, "D3DTSS_COLOROP"},
	{StateClass::TextureStage, "D3DTSS_COLORARG0"},
	{StateClass::TextureStage, "D3DTSS_COLORARG1"},
	{StateClass::TextureStage, "D3DTSS_COLORARG2"},
	{StateClass::TextureStage, "D3DTSS_ALPHAOP"},
	{StateClass::TextureStage, "D3DTSS_ALPHAARG0"},
	{StateClass::TextureStage, "D3DTSS_ALPHAARG1"},
	{StateClass::TextureStage, "D3DTSS_ALPHAARG2"},
	{StateClass::TextureStage, "D3DTSS_RESULTARG"},
	{StateClass::TextureStage, "D3DTSS_BUMPENVMAT00"},
	{StateClass::TextureStage, "D3DTSS_BUMPENVMAT01"},
	{StateClass::TextureStage, "D3DTSS_BUMPENVMAT10"},
	{StateClass::TextureStage, "D3DTSS_BUMPENVMAT11"},
	{StateClass::TextureStage, "D3DTSS_TEXCOORDINDEX"},
	{StateClass::TextureStage, "D3DTSS_BUMPENVLSCALE"},
	{StateClass::TextureStage, "D3DTSS_BUMPENVLOFFSET"},
	{StateClass::TextureStage, "D3DTSS_TEXTURETRANSFORMFLAGS"},
	{StateClass::TextureStage, "D3DTSS_CONSTANT"},
	{StateClass::PatchMode, "NPatchMode"},
	{StateClass::VertexFormat, "FVF"},
	{StateClass::Transform, "D3DTS_PROJECTION"},
	{StateClass::Transform, "D3DTS_VIEW"},
	{StateClass::Transform, "D3DTS_WORLD"},
	{StateClass::Transform, "D3DTS_TEXTURE0"},
	{StateClass::Material, "MaterialDiffuse"},
	{StateClass::Material, "MaterialAmbient"},
	{StateClass::Material, "MaterialSpecular"},
	{StateClass::Material, "MaterialEmissive"},
	{StateClass::Material, "MaterialPower"},
	{StateClass::Light, "LightType"},
	{StateClass::Light, "LightDiffuse"},
	{StateClass::Light, "LightSpecular"},
	{StateClass::Light, "LightAmbient"},
	{StateClass::Light, "LightPosition"},
	{StateClass::Light, "LightDirection"},
	{StateClass::Light, "LightRange"},
	{StateClass::Light, "LightFallOff"},
	{StateClass::Light, "LightAttenuation0"},
	{StateClass::Light, "LightAttenuation1"},
	{StateClass::Light, "LightAttenuation2"},
	{StateClass::Light, "LightTheta"},
	{StateClass::Light, "LightPhi"},
	{StateClass::LightEnable, "LightEnable"},
	{StateClass::VertexShader, "Vertexshader"},
	{StateClass::PixelShader, "Pixelshader"},
	{StateClass::ShaderConstant, "VertexShaderConstantF"},
	{StateClass::ShaderConstant, "VertexShaderConstantB"},
	{StateClass::ShaderConstant, "VertexShaderConstantI"},
	{StateClass::ShaderConstant, "VertexShaderConstant"},
	{StateClass::ShaderConstant, "VertexShaderConstant1"},
	{StateClass::ShaderConstant, "VertexShaderConstant2"},
	{StateClass::ShaderConstant, "VertexShaderConstant3"},
	{StateClass::ShaderConstant, "VertexShaderConstant4"},
	{StateClass::ShaderConstant, "PixelShaderConstantF"},
	{StateClass::ShaderConstant, "PixelShaderConstantB"},
	{StateClass::ShaderConstant, "PixelShaderConstantI"},
	{StateClass::ShaderConstant, "PixelShaderConstant"},
	{StateClass::ShaderConstant, "PixelShaderConstant1"},
	{StateClass::ShaderConstant, "PixelShaderConstant2"},
	{StateClass::ShaderConstant, "PixelShaderConstant3"},
	{StateClass::ShaderConstant, "PixelShaderConstant4"},
	{StateClass::Texture, "Texture"},
	{StateClass::Sampler, "AddressU"},
	{StateClass::Sampler, "AddressV"},
	{StateClass::Sampler, "AddressW"},
	{StateClass::Sampler, "BorderColor"},
	{StateClass::Sampler, "MagFilter"},
	{StateClass::Sampler, "MinFilter"},
	{StateClass::Sampler, "MipFilter"},
	{StateClass::Sampler, "MipMapLodBias"},
	{StateClass::Sampler, "MaxMipLevel"},
	{StateClass::Sampler, "MaxAnisotropy"},
	{StateClass::Sampler, "SRGBTexture"},
	{StateClass::Sampler, "ElementIndex"},
	{StateClass::Sampler, "DMAPOffset"},
	{StateClass::Unknown, "Sampler"},
};

constexpr StateInfo unknownState{StateClass::Unknown, "unknown"};

enum Operation : uint32_t
{
	OpDepthEnable = 0,
	OpFill = 1,
	OpShade = 2,
	OpDepthWrite = 3,
	OpAlphaTest = 4,
	OpLastPixel = 5,
	OpSourceBlend = 6,
	OpDestinationBlend = 7,
	OpCull = 8,
	OpDepthCompare = 9,
	OpAlphaReference = 10,
	OpAlphaCompare = 11,
	OpDither = 12,
	OpBlend = 13,
	OpFog = 14,
	OpSpecular = 15,
	OpFogColor = 16,
	OpFogTable = 17,
	OpFogStart = 18,
	OpFogEnd = 19,
	OpFogDensity = 20,
	OpRangeFog = 21,
	OpStencil = 22,
	OpStencilFail = 23,
	OpStencilDepthFail = 24,
	OpStencilPass = 25,
	OpStencilCompare = 26,
	OpStencilReference = 27,
	OpStencilReadMask = 28,
	OpStencilWriteMask = 29,
	OpTextureFactor = 30,
	OpWrapFirst = 31,
	OpWrapLast = 46,
	OpClipping = 47,
	OpLighting = 48,
	OpFogVertex = 50,
	OpVertexBlend = 58,
	OpClipPlanes = 59,
	OpPointFirst = 60,
	OpPointLast = 67,
	OpMultisample = 68,
	OpSampleMask = 69,
	OpIndexedBlend = 72,
	OpWriteMask = 73,
	OpTween = 74,
	OpBlendOperation = 75,
	OpScissor = 78,
	OpSlopeDepthBias = 79,
	OpLineSmooth = 80,
	OpTwoSided = 88,
	OpBackFail = 89,
	OpBackDepthFail = 90,
	OpBackPass = 91,
	OpBackCompare = 92,
	OpWriteMask1 = 93,
	OpWriteMask3 = 95,
	OpBlendConstant = 96,
	OpSrgbWrite = 97,
	OpDepthBias = 98,
	OpSeparateAlpha = 99,
	OpSourceAlpha = 100,
	OpDestinationAlpha = 101,
	OpAlphaOperation = 102,
	OpStageFirst = 103,
	OpBumpMatrixFirst = 112,
	OpBumpMatrixLast = 115,
	OpTexcoordIndex = 116,
	OpBumpScale = 117,
	OpBumpOffset = 118,
	OpTransformFlags = 119,
	OpStageLast = 120,
	OpVertexShader = 146,
	OpPixelShader = 147,
	OpConstantFirst = 148,
	OpConstantLast = 163,
	OpTexture = 164,
	OpAddressU = 165,
	OpAddressV = 166,
	OpAddressW = 167,
	OpBorderColor = 168,
	OpMagFilter = 169,
	OpMinFilter = 170,
	OpMipFilter = 171,
	OpLodBias = 172,
	OpMaxMipLevel = 173,
	OpMaxAnisotropy = 174,
	OpSrgbTexture = 175,
	OpSamplerLast = 177
};

float asFloat(uint32_t value)
{
	return std::bit_cast<float>(value);
}

std::array<float, 4> colorOf(uint32_t argb)
{
	return {static_cast<float>(argb >> 16 & 0xff) / 255.0f, static_cast<float>(argb >> 8 & 0xff) / 255.0f,
		static_cast<float>(argb & 0xff) / 255.0f, static_cast<float>(argb >> 24) / 255.0f};
}

std::optional<BlendFactor> blendFactor(uint32_t value)
{
	switch (value)
	{
		case 1: return BlendFactor::Zero;
		case 2: return BlendFactor::One;
		case 3: return BlendFactor::SourceColor;
		case 4: return BlendFactor::InverseSourceColor;
		case 5: return BlendFactor::SourceAlpha;
		case 6: return BlendFactor::InverseSourceAlpha;
		case 7: return BlendFactor::DestinationAlpha;
		case 8: return BlendFactor::InverseDestinationAlpha;
		case 9: return BlendFactor::DestinationColor;
		case 10: return BlendFactor::InverseDestinationColor;
		case 11: return BlendFactor::SourceAlphaSaturate;
		case 14: return BlendFactor::ConstantColor;
		case 15: return BlendFactor::InverseConstantColor;
		default: return {};
	}
}

std::optional<BlendOperation> blendOperation(uint32_t value)
{
	if (value < 1 || value > 5)
		return {};
	return static_cast<BlendOperation>(value - 1);
}

std::optional<Compare> compare(uint32_t value)
{
	if (value < 1 || value > 8)
		return {};
	return static_cast<Compare>(value - 1);
}

std::optional<StencilOperation> stencilOperation(uint32_t value)
{
	if (value < 1 || value > 8)
		return {};
	return static_cast<StencilOperation>(value - 1);
}

std::optional<FogFormula> fogFormula(uint32_t value)
{
	if (value > 3)
		return {};
	return static_cast<FogFormula>(value);
}

std::optional<AddressMode> addressMode(uint32_t value)
{
	if (value < 1 || value > 5)
		return {};
	return static_cast<AddressMode>(value - 1);
}

class Decoder
{
public:
	Decoder(PassRecord &record, bool shaders) : m_record(record), m_shaders(shaders) {}

	bool apply(const StateInput &input, uint32_t value)
	{
		const uint32_t op = input.operation;
		const uint32_t index = input.index;
		m_disposition = Disposition::Applied;
		m_reason.clear();
		if (op >= OpTexture && op <= OpSamplerLast)
			sampler(samplerAt(index), op, value);
		else if (op >= OpStageFirst && op <= OpStageLast)
			stage(op, index, value);
		else if (op <= OpAlphaOperation)
			render(op, index, value);
		else if (op >= OpConstantFirst && op <= OpConstantLast)
			unsupported("shader constant through a state value");
		else if (op == OpVertexShader || op == OpPixelShader)
			unsupported("shader through a state value");
		else if (m_shaders)
			ignore("fixed function state under shaders");
		else
			unsupported("fixed function state without shaders");
		note(input);
		return m_disposition != Disposition::Unsupported;
	}

	bool applySampler(SamplerState &state, const StateInput &input, uint32_t value)
	{
		m_disposition = Disposition::Applied;
		m_reason.clear();
		if (input.operation >= OpTexture && input.operation <= OpSamplerLast)
			sampler(state, input.operation, value);
		else
			unsupported("not a sampler state");
		note(input);
		return m_disposition != Disposition::Unsupported;
	}

	void defer(const StateInput &input, const char *reason)
	{
		m_record.deferred.push_back({input});
		m_record.notes.push_back({input.operation, input.index, Disposition::Deferred, reason});
	}

	void constants(const StateInput &input)
	{
		const uint32_t offset = input.operation - OpConstantFirst;
		const bool pixel = offset >= 8;
		const uint32_t kind = offset % 8;
		ShaderConstantWrite write;
		write.pixel = pixel;
		write.bank = kind == 1 ? 'b' : kind == 2 ? 'i' : 'c';
		write.first = input.index;
		write.words = input.words;
		m_record.state.constants.push_back(std::move(write));
		m_record.notes.push_back({input.operation, input.index, Disposition::Applied, {}});
	}

	void texture(SamplerState &state, const StateInput &input)
	{
		state.texture = input.parameter;
		m_record.notes.push_back({input.operation, input.index, Disposition::Applied, {}});
	}

	SamplerState &samplerAt(uint32_t slot)
	{
		for (auto &[index, state] : m_record.samplers)
			if (index == slot)
				return state;
		m_record.samplers.emplace_back(slot, SamplerState{});
		return m_record.samplers.back().second;
	}

private:
	void note(const StateInput &input)
	{
		m_record.notes.push_back({input.operation, input.index, m_disposition, m_reason});
	}

	void ignore(const char *reason)
	{
		m_disposition = Disposition::Ignored;
		m_reason = reason;
	}

	void unsupported(const char *reason)
	{
		m_disposition = Disposition::Unsupported;
		m_reason = reason;
	}

	template <typename T>
	void set(std::optional<T> &field, std::optional<T> value, const char *invalid)
	{
		if (value)
			field = value;
		else
			unsupported(invalid);
	}

	void blendFactorState(std::optional<BlendFactor> &source, std::optional<BlendFactor> &destination, bool isSource,
		uint32_t value)
	{
		if (isSource && (value == 12 || value == 13))
		{
			source = value == 12 ? BlendFactor::SourceAlpha : BlendFactor::InverseSourceAlpha;
			destination = value == 12 ? BlendFactor::InverseSourceAlpha : BlendFactor::SourceAlpha;
			return;
		}
		set(isSource ? source : destination, blendFactor(value), "blend factor without an equivalent");
	}

	void render(uint32_t op, uint32_t index, uint32_t value)
	{
		auto &state = m_record.state;
		if (index != 0)
		{
			unsupported("render state with an index");
			return;
		}
		switch (op)
		{
			case OpDepthEnable:
				state.depthTest = value != 0;
				if (value == 2)
					unsupported("w buffer");
				return;
			case OpFill:
				set(state.fill, value == 1 ? std::optional(FillMode::Point) : value == 2 ? std::optional(FillMode::Wireframe) :
					value == 3 ? std::optional(FillMode::Solid) : std::nullopt, "fill mode");
				return;
			case OpShade:
				if (value == 1)
					unsupported("flat shading");
				else
					ignore("smooth shading is the default");
				return;
			case OpDepthWrite: state.depthWrite = value != 0; return;
			case OpAlphaTest: state.alphaTest = value != 0; return;
			case OpSourceBlend: blendFactorState(state.sourceColor, state.destinationColor, true, value); return;
			case OpDestinationBlend: blendFactorState(state.sourceColor, state.destinationColor, false, value); return;
			case OpCull:
				set(state.cull, value == 1 ? std::optional(CullMode::None) : value == 2 ? std::optional(CullMode::Front) :
					value == 3 ? std::optional(CullMode::Back) : std::nullopt, "cull mode");
				return;
			case OpDepthCompare: set(state.depthCompare, compare(value), "compare function"); return;
			case OpAlphaReference: state.alphaReference = static_cast<uint8_t>(value & 0xff); return;
			case OpAlphaCompare: set(state.alphaCompare, compare(value), "compare function"); return;
			case OpBlend: state.blend = value != 0; return;
			case OpFog: state.fog = value != 0; return;
			case OpFogColor: state.fogColor = colorOf(value); return;
			case OpFogTable: set(state.fogTable, fogFormula(value), "fog formula"); return;
			case OpFogStart: state.fogStart = asFloat(value); return;
			case OpFogEnd: state.fogEnd = asFloat(value); return;
			case OpFogDensity: state.fogDensity = asFloat(value); return;
			case OpRangeFog: state.rangeFog = value != 0; return;
			case OpFogVertex: set(state.fogVertex, fogFormula(value), "fog formula"); return;
			case OpStencil: state.stencilTest = value != 0; return;
			case OpStencilFail: set(state.stencilFront.fail, stencilOperation(value), "stencil operation"); return;
			case OpStencilDepthFail: set(state.stencilFront.depthFail, stencilOperation(value), "stencil operation"); return;
			case OpStencilPass: set(state.stencilFront.pass, stencilOperation(value), "stencil operation"); return;
			case OpStencilCompare: set(state.stencilFront.compare, compare(value), "compare function"); return;
			case OpStencilReference: state.stencilReference = static_cast<uint8_t>(value & 0xff); return;
			case OpStencilReadMask: state.stencilReadMask = static_cast<uint8_t>(value & 0xff); return;
			case OpStencilWriteMask: state.stencilWriteMask = static_cast<uint8_t>(value & 0xff); return;
			case OpTwoSided: state.stencilTwoSided = value != 0; return;
			case OpBackFail: set(state.stencilBack.fail, stencilOperation(value), "stencil operation"); return;
			case OpBackDepthFail: set(state.stencilBack.depthFail, stencilOperation(value), "stencil operation"); return;
			case OpBackPass: set(state.stencilBack.pass, stencilOperation(value), "stencil operation"); return;
			case OpBackCompare: set(state.stencilBack.compare, compare(value), "compare function"); return;
			case OpClipPlanes: state.clipPlaneMask = value & ((1u << clipPlaneCount) - 1); return;
			case OpWriteMask: state.writeMask[0] = static_cast<uint8_t>(value & 0xf); return;
			case OpBlendOperation: set(state.colorOperation, blendOperation(value), "blend operation"); return;
			case OpScissor: state.scissorTest = value != 0; return;
			case OpSlopeDepthBias: state.slopeDepthBias = asFloat(value); return;
			case OpBlendConstant: state.blendConstant = colorOf(value); return;
			case OpSrgbWrite: state.srgbWrite = value != 0; return;
			case OpDepthBias: state.depthBias = asFloat(value); return;
			case OpSeparateAlpha: state.separateAlpha = value != 0; return;
			case OpSourceAlpha: blendFactorState(state.sourceAlpha, state.destinationAlpha, true, value); return;
			case OpDestinationAlpha: blendFactorState(state.sourceAlpha, state.destinationAlpha, false, value); return;
			case OpAlphaOperation: set(state.alphaOperation, blendOperation(value), "blend operation"); return;
			case OpSampleMask:
				if (value != 0xffffffffu)
					unsupported("partial sample mask");
				else
					ignore("full sample mask is the default");
				return;
			default: break;
		}
		if (op >= OpWriteMask1 && op <= OpWriteMask3)
			state.writeMask[op - OpWriteMask1 + 1] = static_cast<uint8_t>(value & 0xf);
		else if (op >= OpWrapFirst && op <= OpWrapLast)
		{
			if (value != 0)
				unsupported("cylindrical texture wrap");
			else
				ignore("texture wrap off is the default");
		}
		else if (op >= OpPointFirst && op <= OpPointLast)
			unsupported("point size and sprites");
		else if (op == OpTextureFactor || op == OpSpecular || op == OpLighting || op == OpVertexBlend ||
			op == OpIndexedBlend || op == OpTween || (op > OpLighting && op < OpVertexBlend))
		{
			if (m_shaders)
				ignore("fixed function state under shaders");
			else
				unsupported("fixed function state without shaders");
		}
		else
			ignore("no effect on Metal and Vulkan");
	}

	void stage(uint32_t op, uint32_t index, uint32_t value)
	{
		if (index >= stageStateCount)
		{
			unsupported("texture stage out of range");
			return;
		}
		auto &stage = m_record.state.stages[index];
		if (op >= OpBumpMatrixFirst && op <= OpBumpMatrixLast)
		{
			if (!stage.bumpMatrix)
				stage.bumpMatrix = std::array<float, 4>{};
			(*stage.bumpMatrix)[op - OpBumpMatrixFirst] = asFloat(value);
		}
		else if (op == OpBumpScale)
			stage.bumpScale = asFloat(value);
		else if (op == OpBumpOffset)
			stage.bumpOffset = asFloat(value);
		else if (op == OpTransformFlags)
		{
			stage.projected = (value & 0x100) != 0;
			stage.transformCount = value & 0xff;
		}
		else if (m_shaders)
			ignore("fixed function stage state under shaders");
		else
			unsupported("fixed function stage state without shaders");
	}

	void sampler(SamplerState &state, uint32_t op, uint32_t value)
	{
		switch (op)
		{
			case OpTexture: unsupported("texture through a state value"); return;
			case OpAddressU: set(state.addressU, addressMode(value), "address mode"); return;
			case OpAddressV: set(state.addressV, addressMode(value), "address mode"); return;
			case OpAddressW: set(state.addressW, addressMode(value), "address mode"); return;
			case OpBorderColor: state.borderColor = colorOf(value); return;
			case OpMagFilter:
			case OpMinFilter:
			{
				auto &field = op == OpMagFilter ? state.magFilter : state.minFilter;
				if (value == 1 || value == 0)
					field = Filter::Nearest;
				else if (value == 2 || value == 3)
					field = Filter::Linear;
				else
					unsupported("filter type");
				if (value == 3)
					state.anisotropic = true;
				return;
			}
			case OpMipFilter:
				if (value <= 2)
					state.mipFilter = static_cast<MipFilter>(value);
				else if (value == 3)
					state.mipFilter = MipFilter::Linear;
				else
					unsupported("mip filter type");
				return;
			case OpLodBias: state.mipLodBias = asFloat(value); return;
			case OpMaxMipLevel: state.maxMipLevel = value; return;
			case OpMaxAnisotropy: state.maxAnisotropy = value; return;
			case OpSrgbTexture: state.srgb = value != 0; return;
			default: ignore("no effect on Metal and Vulkan"); return;
		}
	}

	PassRecord &m_record;
	bool m_shaders;
	Disposition m_disposition = Disposition::Applied;
	std::string m_reason;
};

bool hasShaders(std::span<const StateInput> states)
{
	bool vertex = false, pixel = false;
	for (const auto &state : states)
	{
		vertex = vertex || state.operation == OpVertexShader;
		pixel = pixel || state.operation == OpPixelShader;
	}
	return vertex && pixel;
}

void decodeInto(Decoder &decoder, PassRecord &record, const StateInput &input, SamplerState *sampler)
{
	if (input.operation == OpVertexShader || input.operation == OpPixelShader)
	{
		record.notes.push_back({input.operation, input.index, Disposition::Applied, "shader"});
		return;
	}
	if (input.operation == OpTexture && input.source == StateSource::Parameter)
	{
		decoder.texture(sampler ? *sampler : decoder.samplerAt(input.index), input);
		return;
	}
	if (input.source != StateSource::Constant)
	{
		decoder.defer(input, input.source == StateSource::Parameter ? "value from a parameter" : "value from an expression");
		return;
	}
	if (input.operation >= OpConstantFirst && input.operation <= OpConstantLast)
	{
		decoder.constants(input);
		return;
	}
	if (input.words.size() != 1)
	{
		record.notes.push_back({input.operation, input.index, Disposition::Unsupported, "value is not one word"});
		return;
	}
	if (sampler)
		decoder.applySampler(*sampler, input, input.words[0]);
	else
		decoder.apply(input, input.words[0]);
}

}

const StateInfo &effectState(uint32_t operation)
{
	return operation < effectStateCount ? stateTable[operation] : unknownState;
}

PassRecord decodePass(std::span<const StateInput> states)
{
	PassRecord record;
	Decoder decoder(record, hasShaders(states));
	for (const auto &input : states)
		decodeInto(decoder, record, input, nullptr);
	return record;
}

SamplerState decodeSampler(std::span<const StateInput> states, std::vector<StateNote> &notes,
	std::vector<DeferredState> &deferred)
{
	PassRecord record;
	SamplerState sampler;
	Decoder decoder(record, true);
	for (const auto &input : states)
		decodeInto(decoder, record, input, &sampler);
	notes.insert(notes.end(), record.notes.begin(), record.notes.end());
	deferred.insert(deferred.end(), record.deferred.begin(), record.deferred.end());
	return sampler;
}

bool applyState(PassRecord &record, const StateInput &input, uint32_t value)
{
	Decoder decoder(record, true);
	return decoder.apply(input, value);
}

uint32_t convertWord(ValueType to, ValueType from, uint32_t word)
{
	if (to == from)
		return word;
	switch (to)
	{
		case ValueType::Float:
			if (from == ValueType::Int)
				return std::bit_cast<uint32_t>(static_cast<float>(static_cast<int32_t>(word)));
			if (from == ValueType::Bool)
				return std::bit_cast<uint32_t>(word != 0 ? 1.0f : 0.0f);
			return 0;
		case ValueType::Bool:
			return from == ValueType::Other ? 0 : word != 0 ? 1 : 0;
		case ValueType::Int:
			if (from == ValueType::Float)
			{
				const float value = asFloat(word);
				if (!(value > -2147483904.0f && value < 2147483648.0f))
					return 0x80000000u;
				return static_cast<uint32_t>(static_cast<int32_t>(value));
			}
			if (from == ValueType::Bool)
				return word != 0 ? 1 : 0;
			return 0;
		case ValueType::Other:
			return 0;
	}
	return 0;
}

uint32_t wordFromResult(ValueType to, float result)
{
	return convertWord(to, ValueType::Float, std::bit_cast<uint32_t>(result));
}

const char *dispositionName(Disposition disposition)
{
	switch (disposition)
	{
		case Disposition::Applied: return "applied";
		case Disposition::Deferred: return "deferred";
		case Disposition::Ignored: return "ignored";
		case Disposition::Unsupported: return "unsupported";
	}
	return "unknown";
}

}
