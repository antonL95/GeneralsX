#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>

namespace Render
{
using CreationNote = void (*)(const char *kind, const char *name);
inline std::atomic<CreationNote> CreationNoteHook{nullptr};
inline void Note_Creation(const char *kind, const char *name)
{
	if (const CreationNote note = CreationNoteHook.load(std::memory_order_relaxed))
		note(kind, name);
}

constexpr std::uint32_t MaxVertexStreams = 4;
constexpr std::uint32_t MaxVertexAttributes = 16;
constexpr std::uint32_t MaxColorTargets = 4;
constexpr std::uint32_t MaxPixelTextures = 16;
constexpr std::uint32_t MaxVertexTextures = 4;
constexpr std::uint32_t MaxClipPlanes = 6;
constexpr std::uint32_t MaxInstanceUniformBytes = 65536;
constexpr std::uint32_t FramesInFlight = 2;
constexpr std::uint32_t MaxFloatRegistersVertex = 256;
constexpr std::uint32_t MaxFloatRegistersPixel = 224;
constexpr std::uint32_t MaxIntRegisters = 16;
constexpr std::uint32_t MaxBoolRegisters = 16;

constexpr bool ClipSpaceYUp = true;
constexpr float ClipSpaceDepthNear = 0.0f;
constexpr float ClipSpaceDepthFar = 1.0f;
constexpr bool FramebufferOriginTopLeft = true;
constexpr float ViewportPixelCenterShift = 0.5f;

struct BufferId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };
struct TextureId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };
struct SamplerId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };
struct ShaderId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };
struct VertexLayoutId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };
struct PipelineId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };
struct ReadbackId { std::uint32_t value = 0; explicit operator bool() const { return value != 0; } };

enum class BufferUsage : std::uint8_t
{
	Vertex,
	Index,
	Uniform,
	Storage
};

enum class IndexFormat : std::uint8_t
{
	UInt16,
	UInt32
};

enum class PixelFormat : std::uint8_t
{
	Undefined,
	RGBA8,
	BGRA8,
	BGRX8,
	RGBA16Float,
	R8,
	A8,
	RG8Snorm,
	RGBA8Snorm,
	R32Float,
	BC1,
	BC2,
	BC3,
	Depth16,
	Depth32Float,
	Depth32FloatStencil8,
	Depth24Stencil8,
	BGR5A1,
	BGR5X1,
	B5G6R5,
	RGBA32Float
};

enum class TextureKind : std::uint8_t
{
	Texture2D,
	Cube,
	Volume
};

enum class TextureUsage : std::uint8_t
{
	Sampled = 1 << 0,
	ColorTarget = 1 << 1,
	DepthTarget = 1 << 2,
	CopySource = 1 << 3,
	CopyDestination = 1 << 4
};

constexpr TextureUsage operator|(TextureUsage a, TextureUsage b)
{
	return static_cast<TextureUsage>(static_cast<std::uint8_t>(a) | static_cast<std::uint8_t>(b));
}

constexpr bool Has_Usage(TextureUsage set, TextureUsage flag)
{
	return (static_cast<std::uint8_t>(set) & static_cast<std::uint8_t>(flag)) != 0;
}

enum class AddressMode : std::uint8_t
{
	Wrap,
	Mirror,
	Clamp,
	Border,
	MirrorOnce
};

enum class Filter : std::uint8_t
{
	Nearest,
	Linear,
	Anisotropic
};

enum class MipFilter : std::uint8_t
{
	None,
	Nearest,
	Linear
};

enum class BorderColor : std::uint8_t
{
	TransparentBlack,
	OpaqueBlack,
	OpaqueWhite
};

enum class ShaderStage : std::uint8_t
{
	Vertex,
	Pixel,
	Compute
};

enum class AttributeFormat : std::uint8_t
{
	Float1,
	Float2,
	Float3,
	Float4,
	ColorBGRA8,
	UByte4,
	UByte4Norm,
	Short2,
	Short4,
	Short2Norm,
	Short4Norm,
	Half2,
	Half4
};

enum class StepRate : std::uint8_t
{
	PerVertex,
	PerInstance
};

enum class Topology : std::uint8_t
{
	PointList,
	LineList,
	LineStrip,
	TriangleList,
	TriangleStrip,
	TriangleFan
};

enum class BlendFactor : std::uint8_t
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

enum class BlendOperation : std::uint8_t
{
	Add,
	Subtract,
	ReverseSubtract,
	Min,
	Max
};

enum class CompareFunction : std::uint8_t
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

enum class StencilOperation : std::uint8_t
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

enum class CullMode : std::uint8_t
{
	None,
	Front,
	Back
};

enum class FrontFace : std::uint8_t
{
	Clockwise,
	CounterClockwise
};

enum class FillMode : std::uint8_t
{
	Solid,
	Wireframe
};

enum class LoadAction : std::uint8_t
{
	Load,
	Clear,
	DontCare
};

enum class StoreAction : std::uint8_t
{
	Store,
	DontCare
};

enum ColorWriteMask : std::uint8_t
{
	ColorWriteRed = 1 << 0,
	ColorWriteGreen = 1 << 1,
	ColorWriteBlue = 1 << 2,
	ColorWriteAlpha = 1 << 3,
	ColorWriteAll = 0x0F
};

struct BufferDesc
{
	BufferUsage usage = BufferUsage::Vertex;
	std::uint32_t bytes = 0;
	const void *initialData = nullptr;
	const char *label = nullptr;
};

struct TextureDesc
{
	TextureKind kind = TextureKind::Texture2D;
	PixelFormat format = PixelFormat::RGBA8;
	std::uint32_t width = 1;
	std::uint32_t height = 1;
	std::uint32_t depth = 1;
	std::uint32_t levels = 1;
	std::uint32_t samples = 1;
	TextureUsage usage = TextureUsage::Sampled | TextureUsage::CopyDestination;
	const char *label = nullptr;
};

struct TextureRegion
{
	std::uint32_t level = 0;
	std::uint32_t slice = 0;
	std::uint32_t x = 0;
	std::uint32_t y = 0;
	std::uint32_t z = 0;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
	std::uint32_t depth = 1;
};

struct SamplerDesc
{
	AddressMode addressU = AddressMode::Wrap;
	AddressMode addressV = AddressMode::Wrap;
	AddressMode addressW = AddressMode::Wrap;
	Filter minFilter = Filter::Linear;
	Filter magFilter = Filter::Linear;
	MipFilter mipFilter = MipFilter::Linear;
	std::uint32_t maxAnisotropy = 1;
	float mipLodBias = 0.0f;
	float minLod = 0.0f;
	float maxLod = 1000.0f;
	BorderColor border = BorderColor::TransparentBlack;
};

struct ShaderDesc
{
	ShaderStage stage = ShaderStage::Vertex;
	const std::uint32_t *spirv = nullptr;
	std::size_t spirvWords = 0;
	const char *entryPoint = "main";
	std::uint32_t floatRegisters = 0;
	std::uint32_t intRegisters = 0;
	std::uint32_t boolRegisters = 0;
	std::uint32_t textureSlotMask = 0;
	std::uint64_t sourceHash = 0;
	const char *label = nullptr;
};

constexpr std::uint32_t Uniform_Float_Offset()
{
	return 0;
}

constexpr std::uint32_t Uniform_Int_Offset(const ShaderDesc &desc)
{
	return desc.floatRegisters * 16;
}

constexpr std::uint32_t Uniform_Bool_Offset(const ShaderDesc &desc)
{
	return Uniform_Int_Offset(desc) + desc.intRegisters * 16;
}

struct FixedStageUniforms
{
	float alphaTest[4];
	float fogColor[4];
	float fog[4];
	float bumpMatrix[8][4];
	float bumpLuminance[8][4];
};

static_assert(sizeof(FixedStageUniforms) == 304);

constexpr std::uint32_t Uniform_Fixed_Offset(const ShaderDesc &desc)
{
	return Uniform_Bool_Offset(desc) + 16;
}

struct VertexClipUniforms
{
	float planes[MaxClipPlanes][4];
};

static_assert(sizeof(VertexClipUniforms) == 96);

constexpr std::uint32_t Uniform_Clip_Offset(const ShaderDesc &desc)
{
	return Uniform_Fixed_Offset(desc) + sizeof(FixedStageUniforms);
}

constexpr std::uint32_t Uniform_Block_Bytes(const ShaderDesc &desc)
{
	return Uniform_Clip_Offset(desc) + (desc.stage == ShaderStage::Vertex ? sizeof(VertexClipUniforms) : 0);
}

constexpr std::uint32_t Effective_Anisotropy(const SamplerDesc &desc)
{
	return desc.minFilter == Filter::Anisotropic || desc.magFilter == Filter::Anisotropic ? desc.maxAnisotropy : 1;
}

struct FormatInfo
{
	std::uint32_t blockWidth = 1;
	std::uint32_t blockHeight = 1;
	std::uint32_t blockBytes = 0;
	bool depth = false;
	bool stencil = false;
};

FormatInfo Format_Info(PixelFormat format);

struct VertexAttribute
{
	std::uint32_t location = 0;
	std::uint32_t stream = 0;
	std::uint32_t offset = 0;
	AttributeFormat format = AttributeFormat::Float3;
};

struct VertexStream
{
	std::uint32_t stride = 0;
	StepRate rate = StepRate::PerVertex;
};

struct VertexLayoutDesc
{
	VertexAttribute attributes[MaxVertexAttributes] = {};
	std::uint32_t attributeCount = 0;
	VertexStream streams[MaxVertexStreams] = {};
	std::uint32_t streamCount = 0;
};

struct ColorTargetBlend
{
	bool enabled = false;
	BlendFactor sourceColor = BlendFactor::One;
	BlendFactor destinationColor = BlendFactor::Zero;
	BlendOperation colorOperation = BlendOperation::Add;
	BlendFactor sourceAlpha = BlendFactor::One;
	BlendFactor destinationAlpha = BlendFactor::Zero;
	BlendOperation alphaOperation = BlendOperation::Add;
	std::uint8_t writeMask = ColorWriteAll;
};

struct StencilFace
{
	CompareFunction compare = CompareFunction::Always;
	StencilOperation fail = StencilOperation::Keep;
	StencilOperation depthFail = StencilOperation::Keep;
	StencilOperation pass = StencilOperation::Keep;
};

struct DepthStencilState
{
	bool depthTest = true;
	bool depthWrite = true;
	CompareFunction depthCompare = CompareFunction::LessEqual;
	bool stencilTest = false;
	StencilFace front;
	StencilFace back;
	std::uint8_t stencilReadMask = 0xFF;
	std::uint8_t stencilWriteMask = 0xFF;
};

struct RasterState
{
	CullMode cull = CullMode::Back;
	FrontFace frontFace = FrontFace::Clockwise;
	FillMode fill = FillMode::Solid;
	bool depthBias = false;
	bool depthClip = true;
	std::uint32_t clipPlaneMask = 0;
};

struct TargetFormats
{
	PixelFormat color[MaxColorTargets] = {};
	std::uint32_t colorCount = 0;
	PixelFormat depth = PixelFormat::Undefined;
	std::uint32_t samples = 1;
};

struct PipelineDesc
{
	ShaderId vertexShader;
	ShaderId pixelShader;
	VertexLayoutId vertexLayout;
	Topology topology = Topology::TriangleList;
	ColorTargetBlend blend[MaxColorTargets] = {};
	bool alphaToCoverage = false;
	DepthStencilState depthStencil;
	RasterState raster;
	TargetFormats targets;
	const char *label = nullptr;
};

struct ColorAttachment
{
	TextureId texture;
	std::uint32_t level = 0;
	std::uint32_t slice = 0;
	LoadAction load = LoadAction::Load;
	StoreAction store = StoreAction::Store;
	float clearColor[4] = {0.0f, 0.0f, 0.0f, 0.0f};
	TextureId resolveTarget;
};

struct DepthAttachment
{
	TextureId texture;
	LoadAction depthLoad = LoadAction::Load;
	StoreAction depthStore = StoreAction::Store;
	LoadAction stencilLoad = LoadAction::Load;
	StoreAction stencilStore = StoreAction::Store;
	float clearDepth = 1.0f;
	std::uint8_t clearStencil = 0;
	bool readOnly = false;
};

struct PassDesc
{
	ColorAttachment color[MaxColorTargets] = {};
	std::uint32_t colorCount = 0;
	DepthAttachment depth;
	const char *label = nullptr;
};

struct Viewport
{
	float x = 0.0f;
	float y = 0.0f;
	float width = 0.0f;
	float height = 0.0f;
	float minDepth = 0.0f;
	float maxDepth = 1.0f;
};

struct ScissorRect
{
	std::int32_t x = 0;
	std::int32_t y = 0;
	std::uint32_t width = 0;
	std::uint32_t height = 0;
};

struct DepthBias
{
	float constant = 0.0f;
	float slope = 0.0f;
	float clamp = 0.0f;
};

struct TransientAllocation
{
	BufferId buffer;
	std::uint32_t offset = 0;
	void *cpu = nullptr;
	explicit operator bool() const { return cpu != nullptr; }
};

struct VertexBufferBinding
{
	BufferId buffer;
	std::uint32_t offset = 0;
};

struct TextureBinding
{
	TextureId texture;
	SamplerId sampler;
};

struct UniformBinding
{
	BufferId buffer;
	std::uint32_t offset = 0;
	std::uint32_t bytes = 0;
};

struct StorageBinding
{
	BufferId buffer;
	std::uint32_t offset = 0;
	std::uint32_t bytes = 0;
};

constexpr std::uint32_t StorageSlotCount = 2;
constexpr std::uint32_t PaletteStorageSlot = 0;
constexpr std::uint32_t InstanceStorageSlot = 1;
constexpr std::uint32_t ComputeStorageSlotCount = 3;
constexpr std::uint32_t ComputeThreadsPerGroup = 64;

struct DrawArguments
{
	std::uint32_t vertexCount = 0;
	std::uint32_t firstVertex = 0;
	std::uint32_t instanceCount = 1;
	std::uint32_t firstInstance = 0;
};

struct DrawIndexedArguments
{
	std::uint32_t indexCount = 0;
	std::uint32_t firstIndex = 0;
	std::int32_t baseVertex = 0;
	std::uint32_t instanceCount = 1;
	std::uint32_t firstInstance = 0;
};

struct Capabilities
{
	std::string backendName;
	std::string adapterName;
	bool depth24Stencil8 = false;
	bool depth32FloatStencil8 = false;
	bool bcTextures = false;
	bool packed16 = false;
	bool depthClipControl = false;
	bool float32Filterable = false;
	bool float32Blendable = false;
	bool shaderPipelines = false;
	std::uint32_t maxTextureSize = 0;
	std::uint32_t maxAnisotropy = 1;
	std::uint32_t sampleCountMask = 1;
	std::uint32_t uniformAlignment = 256;
	std::uint32_t storageAlignment = 16;
	std::uint32_t maxInstanceUniformBytes = 0;
};

constexpr bool Is_Float32_Color(PixelFormat format)
{
	return format == PixelFormat::R32Float || format == PixelFormat::RGBA32Float;
}

constexpr bool Uses_Linear_Filter(const SamplerDesc &sampler)
{
	return sampler.minFilter != Filter::Nearest || sampler.magFilter != Filter::Nearest ||
		sampler.mipFilter == MipFilter::Linear;
}

inline bool Supports_Texture_Filter(const Capabilities &caps, PixelFormat format, bool linear)
{
	return caps.float32Filterable || !Is_Float32_Color(format) || !linear;
}

inline bool Supports_Texture_Filter(const Capabilities &caps, PixelFormat format, const SamplerDesc &sampler)
{
	return Supports_Texture_Filter(caps, format, Uses_Linear_Filter(sampler));
}

inline bool Supports_Target_Blend(const Capabilities &caps, const PipelineDesc &pipeline)
{
	if (caps.float32Blendable)
		return true;
	for (std::uint32_t i = 0; i < pipeline.targets.colorCount && i < MaxColorTargets; ++i)
		if (pipeline.blend[i].enabled && Is_Float32_Color(pipeline.targets.color[i]))
			return false;
	return true;
}

struct FrameStats
{
	std::uint32_t passes = 0;
	std::uint32_t draws = 0;
	std::uint32_t pipelineChanges = 0;
	std::uint32_t pipelinesCreated = 0;
	std::uint64_t transientBytes = 0;
	std::uint64_t uploadedBytes = 0;
	double cpuMilliseconds = 0.0;
	double frameSpanMilliseconds = 0.0;
	double gpuMilliseconds = 0.0;
	std::uint64_t gpuAllocatedBytes = 0;
	std::uint64_t ownedBytes = 0;
	std::uint64_t transientHeldBytes = 0;
	std::uint64_t transientPeakBytes = 0;
};

struct FrameWaitStats
{
	double inFlightMs = 0.0;
	double acquireMs = 0.0;
	std::uint32_t skippedFrames = 0;
};

struct PresentDesc
{
	TextureId source;
	ScissorRect destination;
	float clearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
	const std::uint16_t *gammaRamp = nullptr;
};

struct DrawRecord
{
	std::uint32_t sequence = 0;
	bool indexed = false;
	IndexFormat indexFormat = IndexFormat::UInt16;
	BufferId indexBuffer;
	std::uint32_t indexOffset = 0;
	PipelineId pipeline;
	const PipelineDesc *pipelineDesc = nullptr;
	const VertexLayoutDesc *vertexLayout = nullptr;
	const VertexBufferBinding *vertexBuffers = nullptr;
	const void *const *vertexBytes = nullptr;
	const void *indexBytes = nullptr;
	const TextureBinding *pixelTextures = nullptr;
	const TextureBinding *vertexTextures = nullptr;
	const void *vertexUniforms = nullptr;
	std::uint32_t vertexUniformBytes = 0;
	const void *pixelUniforms = nullptr;
	std::uint32_t pixelUniformBytes = 0;
	Viewport viewport;
	ScissorRect scissor;
	DepthBias depthBias;
	std::uint8_t stencilReference = 0;
	DrawArguments drawArguments;
	DrawIndexedArguments arguments;
	const char *label = nullptr;
};

class DrawRecorder
{
public:
	virtual ~DrawRecorder() = default;
	virtual void Frame(std::uint32_t logicFrame) = 0;
	virtual void Record(const DrawRecord &record) = 0;
	virtual void Name_Texture(TextureId texture, const char *name) = 0;
};

class Device
{
public:
	virtual ~Device() = default;

	virtual const Capabilities &Caps() const = 0;

	virtual BufferId Create_Buffer(const BufferDesc &desc) = 0;
	virtual void Update_Buffer(BufferId buffer, std::uint32_t offset, const void *data, std::uint32_t bytes) = 0;
	virtual void Release_Buffer(BufferId buffer) = 0;

	virtual TextureId Create_Texture(const TextureDesc &desc) = 0;
	virtual void Upload_Texture(TextureId texture, const TextureRegion &region, const void *data, std::uint32_t rowPitch,
		std::uint32_t slicePitch) = 0;
	virtual void Release_Texture(TextureId texture) = 0;
	virtual std::uint64_t Flush_Uploads() = 0;

	virtual SamplerId Create_Sampler(const SamplerDesc &desc) = 0;

	virtual ShaderId Create_Shader(const ShaderDesc &desc, std::string *error) = 0;
	virtual void Release_Shader(ShaderId shader) = 0;

	virtual VertexLayoutId Create_Vertex_Layout(const VertexLayoutDesc &desc) = 0;
	virtual PipelineId Create_Pipeline(const PipelineDesc &desc, std::string *error) = 0;
	virtual PipelineId Create_Compute_Pipeline(ShaderId shader, std::string *error) = 0;
	virtual void Dispatch(PipelineId pipeline, std::span<const StorageBinding> storage,
		const UniformBinding &uniforms, std::uint32_t groups) = 0;
	virtual std::uint32_t Pipeline_Cache_Size() const = 0;

	virtual void Begin_Frame() = 0;
	virtual void End_Frame() = 0;
	virtual std::uint64_t Frame_Index() const = 0;
	virtual TextureId Backbuffer() const = 0;
	virtual void Resize_Backbuffer(std::uint32_t width, std::uint32_t height) = 0;

	virtual TransientAllocation Allocate_Transient(BufferUsage usage, std::uint32_t bytes) = 0;

	virtual void Begin_Pass(const PassDesc &desc) = 0;
	virtual void End_Pass() = 0;

	virtual void Set_Pipeline(PipelineId pipeline) = 0;
	virtual void Set_Viewport(const Viewport &viewport) = 0;
	virtual void Set_Scissor(const ScissorRect &scissor) = 0;
	virtual void Set_Depth_Bias(const DepthBias &bias) = 0;
	virtual void Set_Stencil_Reference(std::uint8_t reference) = 0;
	virtual void Set_Blend_Constant(const float color[4]) = 0;
	virtual void Set_Vertex_Buffers(std::uint32_t firstStream, const VertexBufferBinding *bindings, std::uint32_t count) = 0;
	virtual void Set_Index_Buffer(BufferId buffer, std::uint32_t offset, IndexFormat format) = 0;
	virtual void Set_Uniforms(ShaderStage stage, const UniformBinding &binding) = 0;
	virtual void Set_Instance_Uniforms(ShaderStage stage, const UniformBinding &binding) = 0;
	virtual void Set_Storage(ShaderStage stage, std::uint32_t slot, const StorageBinding &binding) = 0;
	std::uint64_t Draw_Sequence() const { return DrawSequence; }
	virtual bool Set_Textures(ShaderStage stage, std::uint32_t firstSlot, const TextureBinding *bindings, std::uint32_t count) = 0;

	virtual void Draw(const DrawArguments &arguments) = 0;
	virtual void Draw_Indexed(const DrawIndexedArguments &arguments) = 0;
	virtual bool Try_Draw_Indexed(const DrawIndexedArguments &) { return false; }

	virtual void Copy_Texture(TextureId source, const TextureRegion &sourceRegion, TextureId destination,
		const TextureRegion &destinationRegion) = 0;
	virtual bool Copy_Buffer(BufferId source, BufferId destination, std::uint32_t bytes) = 0;
	virtual ReadbackId Read_Texture(TextureId texture, const TextureRegion &region) = 0;
	virtual ReadbackId Read_Buffer(BufferId, std::uint32_t, std::uint32_t) { return {}; }
	virtual bool Readback_Ready(ReadbackId readback) const = 0;
	virtual bool Take_Readback(ReadbackId readback, void *destination, std::uint32_t rowPitch) = 0;

	virtual void Present_Texture(const PresentDesc &desc) = 0;

	virtual void Push_Label(const char *label) = 0;
	virtual void Pop_Label() = 0;

	virtual void Set_Recorder(DrawRecorder *recorder) = 0;
	void Set_Draw_Audit_Frame(std::uint32_t frame) { DrawAuditFrame = frame; }
	virtual const FrameStats &Last_Frame_Stats() const = 0;
	virtual FrameWaitStats Take_Frame_Wait_Stats() { return {}; }
	void Set_Window_Minimized(bool minimized) { WindowMinimized.store(minimized, std::memory_order_relaxed); }

protected:
	bool Window_Minimized() const { return WindowMinimized.load(std::memory_order_relaxed); }

	std::uint32_t DrawAuditFrame = 0;
	std::uint64_t DrawSequence = 0;
	std::atomic<bool> WindowMinimized{false};
};

enum class Backend : std::uint8_t
{
	Metal,
	Vulkan
};

bool Backend_Available(Backend backend);
std::unique_ptr<Device> Create_Device(Backend backend, void *nativeWindow, std::string *error);
std::unique_ptr<Device> Create_Offscreen_Device(Backend backend, std::string *error);
}
