#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace RetailShader
{

constexpr unsigned effectStateCount = 179;
constexpr unsigned colorTargetCount = 4;
constexpr unsigned clipPlaneCount = 6;
constexpr unsigned stageStateCount = 8;

enum class StateClass : uint8_t
{
	Render,
	TextureStage,
	PatchMode,
	VertexFormat,
	Transform,
	Material,
	Light,
	LightEnable,
	VertexShader,
	PixelShader,
	ShaderConstant,
	Texture,
	Sampler,
	Unknown
};

struct StateInfo
{
	StateClass stateClass;
	const char *name;
};

const StateInfo &effectState(uint32_t operation);

enum class StateSource : uint8_t
{
	Constant,
	Parameter,
	Program
};

enum class ValueType : uint8_t
{
	Bool,
	Int,
	Float,
	Other
};

struct StateInput
{
	uint32_t operation = 0;
	uint32_t index = 0;
	StateSource source = StateSource::Constant;
	ValueType type = ValueType::Int;
	std::vector<uint32_t> words;
	std::string parameter;
	std::vector<uint8_t> program;
};

enum class BlendFactor : uint8_t
{
	Zero,
	One,
	SourceColor,
	InverseSourceColor,
	SourceAlpha,
	InverseSourceAlpha,
	DestinationColor,
	InverseDestinationColor,
	DestinationAlpha,
	InverseDestinationAlpha,
	SourceAlphaSaturate,
	ConstantColor,
	InverseConstantColor
};

enum class BlendOperation : uint8_t
{
	Add,
	Subtract,
	ReverseSubtract,
	Min,
	Max
};

enum class Compare : uint8_t
{
	Never,
	Less,
	Equal,
	LessEqual,
	Greater,
	NotEqual,
	GreaterEqual,
	Always
};

enum class StencilOperation : uint8_t
{
	Keep,
	Zero,
	Replace,
	IncrementClamp,
	DecrementClamp,
	Invert,
	IncrementWrap,
	DecrementWrap
};

enum class CullMode : uint8_t
{
	None,
	Front,
	Back
};

enum class FillMode : uint8_t
{
	Solid,
	Wireframe,
	Point
};

enum class AddressMode : uint8_t
{
	Wrap,
	Mirror,
	Clamp,
	Border,
	MirrorOnce
};

enum class Filter : uint8_t
{
	Nearest,
	Linear
};

enum class MipFilter : uint8_t
{
	None,
	Nearest,
	Linear
};

enum class FogFormula : uint8_t
{
	None,
	Exp,
	Exp2,
	Linear
};

struct StencilFaceState
{
	std::optional<Compare> compare;
	std::optional<StencilOperation> fail;
	std::optional<StencilOperation> depthFail;
	std::optional<StencilOperation> pass;
};

struct StageState
{
	std::optional<std::array<float, 4>> bumpMatrix;
	std::optional<float> bumpScale;
	std::optional<float> bumpOffset;
	std::optional<bool> projected;
	std::optional<uint32_t> transformCount;
};

struct ShaderConstantWrite
{
	bool pixel = false;
	char bank = 'c';
	uint32_t first = 0;
	std::vector<uint32_t> words;
};

struct PassState
{
	std::optional<bool> depthTest;
	std::optional<bool> depthWrite;
	std::optional<Compare> depthCompare;

	std::optional<bool> stencilTest;
	std::optional<bool> stencilTwoSided;
	StencilFaceState stencilFront;
	StencilFaceState stencilBack;
	std::optional<uint8_t> stencilReadMask;
	std::optional<uint8_t> stencilWriteMask;
	std::optional<uint8_t> stencilReference;

	std::optional<bool> blend;
	std::optional<BlendFactor> sourceColor;
	std::optional<BlendFactor> destinationColor;
	std::optional<BlendOperation> colorOperation;
	std::optional<bool> separateAlpha;
	std::optional<BlendFactor> sourceAlpha;
	std::optional<BlendFactor> destinationAlpha;
	std::optional<BlendOperation> alphaOperation;
	std::array<std::optional<uint8_t>, colorTargetCount> writeMask{};
	std::optional<std::array<float, 4>> blendConstant;

	std::optional<CullMode> cull;
	std::optional<FillMode> fill;
	std::optional<uint32_t> clipPlaneMask;
	std::optional<bool> scissorTest;
	std::optional<float> depthBias;
	std::optional<float> slopeDepthBias;

	std::optional<bool> alphaTest;
	std::optional<Compare> alphaCompare;
	std::optional<uint8_t> alphaReference;

	std::optional<bool> fog;
	std::optional<std::array<float, 4>> fogColor;
	std::optional<FogFormula> fogTable;
	std::optional<FogFormula> fogVertex;
	std::optional<float> fogStart;
	std::optional<float> fogEnd;
	std::optional<float> fogDensity;
	std::optional<bool> rangeFog;

	std::optional<bool> srgbWrite;

	std::array<StageState, stageStateCount> stages{};
	std::vector<ShaderConstantWrite> constants;
};

struct SamplerState
{
	std::string texture;
	std::optional<AddressMode> addressU;
	std::optional<AddressMode> addressV;
	std::optional<AddressMode> addressW;
	std::optional<std::array<float, 4>> borderColor;
	std::optional<Filter> magFilter;
	std::optional<Filter> minFilter;
	std::optional<MipFilter> mipFilter;
	std::optional<bool> anisotropic;
	std::optional<float> mipLodBias;
	std::optional<uint32_t> maxMipLevel;
	std::optional<uint32_t> maxAnisotropy;
	std::optional<bool> srgb;
};

enum class Disposition : uint8_t
{
	Applied,
	Deferred,
	Ignored,
	Unsupported
};

struct StateNote
{
	uint32_t operation = 0;
	uint32_t index = 0;
	Disposition disposition = Disposition::Applied;
	std::string reason;
};

struct DeferredState
{
	StateInput input;
};

struct PassRecord
{
	PassState state;
	std::vector<std::pair<uint32_t, SamplerState>> samplers;
	std::vector<DeferredState> deferred;
	std::vector<StateNote> notes;
};

PassRecord decodePass(std::span<const StateInput> states);
SamplerState decodeSampler(std::span<const StateInput> states, std::vector<StateNote> &notes,
	std::vector<DeferredState> &deferred);
bool applyState(PassRecord &record, const StateInput &input, uint32_t value);
const char *dispositionName(Disposition disposition);
uint32_t convertWord(ValueType to, ValueType from, uint32_t word);
uint32_t wordFromResult(ValueType to, float result);

}
