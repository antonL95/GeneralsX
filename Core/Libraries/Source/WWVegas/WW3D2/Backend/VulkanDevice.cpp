#include "RenderDevice.h"
#include "RenderDrawRecording.h"
#include "RenderMemoryPools.h"
#include "RenderTransientChunks.h"
#include "VulkanShaders.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>
#include <vulkan/vulkan.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

#include "VulkanPresentFrag.h"
#include "VulkanPresentVert.h"

namespace Render
{
namespace
{
constexpr std::uint32_t BackbufferTextureValue = 1;
constexpr VkDeviceSize StagingChunkBytes = 8u << 20;
constexpr VkDeviceSize StagingAlignment = 16;
constexpr VkDeviceSize LooseFlushBytes = 64u << 20;
constexpr std::size_t FrameStagingChunksKept = 2;
constexpr std::size_t LooseStagingChunksKept = LooseFlushBytes / StagingChunkBytes;
constexpr std::size_t LooseArenasInFlight = 2;
constexpr std::uint32_t PresentRampEntries = 256;
constexpr std::uint32_t PresentSetsPerFrame = 64;
constexpr std::uint32_t TimestampQueries = 2;
constexpr std::uint32_t DrawSetsPerPool = 1024;
constexpr std::uint32_t EmptyUniformBytes = 16384;

std::atomic<std::uint64_t> ValidationErrorCount{0};

VKAPI_ATTR VkBool32 VKAPI_CALL Validation_Callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
	VkDebugUtilsMessageTypeFlagsEXT, const VkDebugUtilsMessengerCallbackDataEXT *data, void *)
{
	if ((severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0)
		ValidationErrorCount.fetch_add(1, std::memory_order_relaxed);
	if (data != nullptr && data->pMessage != nullptr)
	{
		const char *label = (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0 ? "Validation Error" : "Validation Warning";
		const char *id = data->pMessageIdName != nullptr ? data->pMessageIdName : "unknown";
		std::fprintf(stderr, "%s: [ %s ] %s\n", label, id, data->pMessage);
	}
	return VK_FALSE;
}

void Destroy_Debug_Messenger(VkInstance instance, VkDebugUtilsMessengerEXT &messenger)
{
	if (instance == VK_NULL_HANDLE || messenger == VK_NULL_HANDLE)
		return;
	auto destroy = reinterpret_cast<PFN_vkDestroyDebugUtilsMessengerEXT>(
		vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT"));
	if (destroy != nullptr)
		destroy(instance, messenger, nullptr);
	messenger = VK_NULL_HANDLE;
}

std::uint32_t Align(std::uint32_t value, std::uint32_t alignment)
{
	return (value + alignment - 1) / alignment * alignment;
}

std::uint32_t Blocks(std::uint32_t pixels, std::uint32_t block)
{
	return (pixels + block - 1) / block;
}

struct FrameRange
{
	std::uint32_t first = 0;
	std::uint32_t last = 0;
};

void Parse_Frame_List(const char *spec, std::vector<FrameRange> &ranges)
{
	const char *cursor = spec;
	while (cursor && *cursor)
	{
		while (*cursor == ' ' || *cursor == '\t' || *cursor == ',')
			++cursor;
		if (!*cursor)
			break;
		char *end = nullptr;
		const unsigned long first = std::strtoul(cursor, &end, 10);
		if (end == cursor)
			break;
		unsigned long last = first;
		cursor = end;
		while (*cursor == ' ' || *cursor == '\t')
			++cursor;
		if (*cursor == '-')
		{
			++cursor;
			while (*cursor == ' ' || *cursor == '\t')
				++cursor;
			const unsigned long parsedLast = std::strtoul(cursor, &end, 10);
			if (end == cursor)
				break;
			last = parsedLast;
			cursor = end;
		}
		if (first <= last)
			ranges.push_back({static_cast<std::uint32_t>(first), static_cast<std::uint32_t>(last)});
		while (*cursor == ' ' || *cursor == '\t')
			++cursor;
		if (*cursor == ',')
			++cursor;
		else if (*cursor)
			break;
	}
}

VkFormat Vulkan_Format(PixelFormat format)
{
	switch (format)
	{
	case PixelFormat::Undefined:
		return VK_FORMAT_UNDEFINED;
	case PixelFormat::RGBA8:
		return VK_FORMAT_R8G8B8A8_UNORM;
	case PixelFormat::BGRA8:
	case PixelFormat::BGRX8:
		return VK_FORMAT_B8G8R8A8_UNORM;
	case PixelFormat::RGBA16Float:
		return VK_FORMAT_R16G16B16A16_SFLOAT;
	case PixelFormat::RGBA32Float:
		return VK_FORMAT_R32G32B32A32_SFLOAT;
	case PixelFormat::R8:
	case PixelFormat::A8:
		return VK_FORMAT_R8_UNORM;
	case PixelFormat::RG8Snorm:
		return VK_FORMAT_R8G8_SNORM;
	case PixelFormat::RGBA8Snorm:
		return VK_FORMAT_R8G8B8A8_SNORM;
	case PixelFormat::R32Float:
		return VK_FORMAT_R32_SFLOAT;
	case PixelFormat::BGR5A1:
	case PixelFormat::BGR5X1:
		return VK_FORMAT_A1R5G5B5_UNORM_PACK16;
	case PixelFormat::B5G6R5:
		return VK_FORMAT_R5G6B5_UNORM_PACK16;
	case PixelFormat::BC1:
		return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
	case PixelFormat::BC2:
		return VK_FORMAT_BC2_UNORM_BLOCK;
	case PixelFormat::BC3:
		return VK_FORMAT_BC3_UNORM_BLOCK;
	case PixelFormat::Depth16:
		return VK_FORMAT_D16_UNORM;
	case PixelFormat::Depth32Float:
		return VK_FORMAT_D32_SFLOAT;
	case PixelFormat::Depth32FloatStencil8:
		return VK_FORMAT_D32_SFLOAT_S8_UINT;
	case PixelFormat::Depth24Stencil8:
		return VK_FORMAT_D24_UNORM_S8_UINT;
	}
	return VK_FORMAT_UNDEFINED;
}

VkComponentMapping Sampled_Swizzle(PixelFormat format)
{
	if (format == PixelFormat::BGRX8 || format == PixelFormat::BGR5X1)
		return {VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
			VK_COMPONENT_SWIZZLE_ONE};
	if (format == PixelFormat::A8)
		return {VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_ZERO, VK_COMPONENT_SWIZZLE_R};
	if (format == PixelFormat::R32Float)
		return {VK_COMPONENT_SWIZZLE_R, VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE, VK_COMPONENT_SWIZZLE_ONE};
	return {};
}

VkImageAspectFlags Format_Aspects(PixelFormat format)
{
	const FormatInfo info = Format_Info(format);
	if (!info.depth)
		return VK_IMAGE_ASPECT_COLOR_BIT;
	return info.stencil ? VK_IMAGE_ASPECT_DEPTH_BIT | VK_IMAGE_ASPECT_STENCIL_BIT : VK_IMAGE_ASPECT_DEPTH_BIT;
}

VkSamplerAddressMode Vulkan_Address(AddressMode mode, bool mirrorOnce)
{
	switch (mode)
	{
	case AddressMode::Wrap:
		return VK_SAMPLER_ADDRESS_MODE_REPEAT;
	case AddressMode::Mirror:
		return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
	case AddressMode::Clamp:
		return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
	case AddressMode::Border:
		return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
	case AddressMode::MirrorOnce:
		return mirrorOnce ? VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
	}
	return VK_SAMPLER_ADDRESS_MODE_REPEAT;
}

VkBorderColor Vulkan_Border(BorderColor border)
{
	switch (border)
	{
	case BorderColor::TransparentBlack:
		return VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	case BorderColor::OpaqueBlack:
		return VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
	case BorderColor::OpaqueWhite:
		return VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
	}
	return VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
}

VkAttachmentLoadOp Vulkan_Load(LoadAction action)
{
	switch (action)
	{
	case LoadAction::Load:
		return VK_ATTACHMENT_LOAD_OP_LOAD;
	case LoadAction::Clear:
		return VK_ATTACHMENT_LOAD_OP_CLEAR;
	case LoadAction::DontCare:
		return VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	}
	return VK_ATTACHMENT_LOAD_OP_LOAD;
}

VkAttachmentStoreOp Vulkan_Store(StoreAction action)
{
	return action == StoreAction::Store ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
}

std::string Vulkan_Error(const char *what, VkResult result)
{
	return std::string(what) + " failed with VkResult " + std::to_string(static_cast<int>(result));
}

void Full_Barrier(VkCommandBuffer commands)
{
	VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	memory.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	memory.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
	memory.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	memory.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &memory;
	vkCmdPipelineBarrier2(commands, &dependency);
}

void Host_Barrier(VkCommandBuffer commands)
{
	VkMemoryBarrier2 memory{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
	memory.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	memory.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
	memory.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
	memory.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
	VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.memoryBarrierCount = 1;
	dependency.pMemoryBarriers = &memory;
	vkCmdPipelineBarrier2(commands, &dependency);
}

void Layout_Barrier(VkCommandBuffer commands, VkImage image, VkImageAspectFlags aspects, VkImageLayout from, VkImageLayout to)
{
	VkImageMemoryBarrier2 barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2};
	barrier.srcStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.srcAccessMask = VK_ACCESS_2_MEMORY_WRITE_BIT;
	barrier.dstStageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
	barrier.dstAccessMask = VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT;
	barrier.oldLayout = from;
	barrier.newLayout = to;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange = {aspects, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS};
	VkDependencyInfo dependency{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
	dependency.imageMemoryBarrierCount = 1;
	dependency.pImageMemoryBarriers = &barrier;
	vkCmdPipelineBarrier2(commands, &dependency);
}

struct Allocation
{
	PoolAllocation pool;
	VkDeviceMemory memory = VK_NULL_HANDLE;
	VkDeviceSize offset = 0;
	VkDeviceSize size = 0;
	void *mapped = nullptr;
};

struct MemoryBlock
{
	VkDeviceMemory memory = VK_NULL_HANDLE;
	void *mapped = nullptr;
};

struct BufferEntry
{
	VkBuffer buffer = VK_NULL_HANDLE;
	Allocation memory;
	VkDeviceSize size = 0;
};

struct TextureEntry
{
	VkImage image = VK_NULL_HANDLE;
	Allocation memory;
	TextureDesc desc;
	VkFormat format = VK_FORMAT_UNDEFINED;
	VkImageView sampled = VK_NULL_HANDLE;
	std::map<std::pair<std::uint32_t, std::uint32_t>, VkImageView> targets;
};

struct ReadbackEntry
{
	BufferEntry staging;
	std::uint32_t rowBytes = 0;
	std::uint32_t rows = 0;
	std::uint64_t value = 0;
	VkFormat depthFormat = VK_FORMAT_UNDEFINED;
	std::uint32_t width = 0;
};

struct StagingArena
{
	std::vector<BufferEntry> chunks;
	std::size_t chunk = 0;
	VkDeviceSize offset = 0;
	VkDeviceSize used = 0;
};

struct StagedBytes
{
	VkBuffer buffer = VK_NULL_HANDLE;
	VkDeviceSize offset = 0;
	explicit operator bool() const { return buffer != VK_NULL_HANDLE; }
};

struct FrameSlot
{
	VkCommandPool pool = VK_NULL_HANDLE;
	VkCommandBuffer upload = VK_NULL_HANDLE;
	VkCommandBuffer main = VK_NULL_HANDLE;
	VkQueryPool timestamps = VK_NULL_HANDLE;
	VkDescriptorPool descriptors = VK_NULL_HANDLE;
	std::vector<VkDescriptorPool> drawPools;
	std::size_t drawPool = 0;
	VkSemaphore acquired = VK_NULL_HANDLE;
	std::uint64_t value = 0;
	bool timed = false;
	std::vector<std::uint32_t> chunks;
	std::size_t chunk = 0;
	std::uint32_t offset = 0;
	StagingArena staging;
};

struct Retired
{
	std::uint64_t value = 0;
	std::function<void()> release;
};

using SamplerKey = std::array<std::uint32_t, 11>;

SamplerKey Sampler_Key(const SamplerDesc &desc)
{
	std::uint32_t bias = 0;
	std::uint32_t minLod = 0;
	std::uint32_t maxLod = 0;
	std::memcpy(&bias, &desc.mipLodBias, sizeof(bias));
	std::memcpy(&minLod, &desc.minLod, sizeof(minLod));
	std::memcpy(&maxLod, &desc.maxLod, sizeof(maxLod));
	return {static_cast<std::uint32_t>(desc.addressU), static_cast<std::uint32_t>(desc.addressV),
		static_cast<std::uint32_t>(desc.addressW), static_cast<std::uint32_t>(desc.minFilter),
		static_cast<std::uint32_t>(desc.magFilter), static_cast<std::uint32_t>(desc.mipFilter), Effective_Anisotropy(desc), bias,
		minLod, maxLod, static_cast<std::uint32_t>(desc.border)};
}

struct Context
{
	VkInstance instance = VK_NULL_HANDLE;
	VkDebugUtilsMessengerEXT debugMessenger = VK_NULL_HANDLE;
	VkSurfaceKHR surface = VK_NULL_HANDLE;
	VkPhysicalDevice physical = VK_NULL_HANDLE;
	VkDevice device = VK_NULL_HANDLE;
	VkQueue queue = VK_NULL_HANDLE;
	std::uint32_t family = 0;
	bool compute = false;
	bool debugUtils = false;
	bool memoryBudget = false;
	VkPhysicalDeviceFeatures features{};
	bool mirrorOnce = false;
	bool maintenance5 = false;
};

class VulkanDevice final : public Device
{
public:
	VulkanDevice(const Context &context, SDL_Window *window)
		: Vk(context)
		, Window(window)
	{
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(Vk.physical, &properties);
		vkGetPhysicalDeviceMemoryProperties(Vk.physical, &Memory);
		Limits = properties.limits;
		Capability.backendName = "vulkan";
		Capability.adapterName = properties.deviceName;
		Capability.depth24Stencil8 = Depth_Format_Supported(VK_FORMAT_D24_UNORM_S8_UINT);
		Capability.depth32FloatStencil8 = Depth_Format_Supported(VK_FORMAT_D32_SFLOAT_S8_UINT);
		constexpr VkFormatFeatureFlags SampledFeatures = VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT |
			VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT | VK_FORMAT_FEATURE_TRANSFER_SRC_BIT |
			VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
		Capability.bcTextures = Vk.features.textureCompressionBC == VK_TRUE &&
			Format_Has(VK_FORMAT_BC1_RGBA_UNORM_BLOCK, SampledFeatures) &&
			Format_Has(VK_FORMAT_BC2_UNORM_BLOCK, SampledFeatures) &&
			Format_Has(VK_FORMAT_BC3_UNORM_BLOCK, SampledFeatures);
		Capability.depthClipControl = Vk.features.depthClamp == VK_TRUE;
		Capability.sampleCountMask = Target_Sample_Counts();
		constexpr VkFormatFeatureFlags Packed16Features = SampledFeatures | VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT |
			VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT;
		Capability.packed16 = Format_Has(VK_FORMAT_A1R5G5B5_UNORM_PACK16, Packed16Features) &&
			Format_Has(VK_FORMAT_R5G6B5_UNORM_PACK16, Packed16Features);
		Capability.float32Filterable = Format_Has(VK_FORMAT_R32_SFLOAT, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) &&
			Format_Has(VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT);
		Capability.float32Blendable = Format_Has(VK_FORMAT_R32_SFLOAT, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT) &&
			Format_Has(VK_FORMAT_R32G32B32A32_SFLOAT, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT);
		ClipDistances = Vk.features.shaderClipDistance == VK_TRUE && Limits.maxClipDistances >= 6;
		Capability.maxTextureSize = Limits.maxImageDimension2D;
		Capability.maxAnisotropy =
			Vk.features.samplerAnisotropy == VK_TRUE ? std::max<std::uint32_t>(1, std::uint32_t(Limits.maxSamplerAnisotropy)) : 1;
		Capability.uniformAlignment =
			std::max<std::uint32_t>(256, std::uint32_t(Limits.minUniformBufferOffsetAlignment));
		Capability.storageAlignment =
			std::max<std::uint32_t>(16, std::uint32_t(Limits.minStorageBufferOffsetAlignment));
		Capability.maxInstanceUniformBytes = std::min<std::uint32_t>(Limits.maxUniformBufferRange, MaxInstanceUniformBytes);
		std::uint32_t families = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(Vk.physical, &families, nullptr);
		std::vector<VkQueueFamilyProperties> familyProperties(families);
		vkGetPhysicalDeviceQueueFamilyProperties(Vk.physical, &families, familyProperties.data());
		Timestamps = familyProperties[Vk.family].timestampValidBits != 0 && Limits.timestampPeriod > 0.0f;
		HostMemoryDevice = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
		Pools = std::make_unique<MemoryPools>(MemoryBlockSource{
			[this](std::uint32_t type, std::uint64_t bytes, std::uint64_t &handle) { return Create_Block(type, bytes, handle); },
			[this](std::uint64_t handle) { Destroy_Block(handle); }});
	}

	~VulkanDevice() override
	{
		if (Vk.device == VK_NULL_HANDLE)
			return;
		if (InFrame)
			End_Frame();
		Flush_Loose();
		vkDeviceWaitIdle(Vk.device);
		Collect(UINT64_MAX);
		for (FrameSlot &slot : Slots)
			Destroy_Arena(slot.staging);
		for (auto &arena : LooseArenas)
			Destroy_Arena(arena.second);
		Destroy_Arena(LooseStaging);
		for (auto &readback : Readbacks)
			Destroy_Buffer(readback.second.staging);
		for (auto &buffer : Buffers)
			Destroy_Buffer(buffer.second);
		for (auto &texture : Textures)
			Destroy_Texture(texture.second);
		Destroy_Texture(RampTexture);
		for (TextureEntry &empty : EmptyTextures)
			Destroy_Texture(empty);
		Destroy_Buffer(MissingAttributes);
		Destroy_Buffer(EmptyUniforms);
		for (auto &pipeline : Pipelines)
			vkDestroyPipeline(Vk.device, pipeline.second.pipeline, nullptr);
		for (auto &pipeline : ComputePipelines)
			vkDestroyPipeline(Vk.device, pipeline.second.pipeline, nullptr);
		Shaders.destroy(Vk.device);
		vkDestroyPipelineLayout(Vk.device, ComputeLayout, nullptr);
		vkDestroyDescriptorSetLayout(Vk.device, ComputeSetLayout, nullptr);
		vkDestroyPipelineLayout(Vk.device, DrawLayout, nullptr);
		vkDestroyDescriptorSetLayout(Vk.device, DrawSetLayout, nullptr);
		Destroy_Swapchain();
		for (auto &sampler : Samplers)
			vkDestroySampler(Vk.device, sampler.second.state, nullptr);
		vkDestroySampler(Vk.device, PresentLinear, nullptr);
		vkDestroySampler(Vk.device, PresentNearest, nullptr);
		for (auto &pipeline : PresentPipelines)
			vkDestroyPipeline(Vk.device, pipeline.second, nullptr);
		vkDestroyPipelineLayout(Vk.device, PresentLayout, nullptr);
		vkDestroyDescriptorSetLayout(Vk.device, PresentSetLayout, nullptr);
		vkDestroyShaderModule(Vk.device, PresentVertex, nullptr);
		vkDestroyShaderModule(Vk.device, PresentFragment, nullptr);
		for (FrameSlot &slot : Slots)
		{
			vkDestroyCommandPool(Vk.device, slot.pool, nullptr);
			vkDestroyQueryPool(Vk.device, slot.timestamps, nullptr);
			vkDestroyDescriptorPool(Vk.device, slot.descriptors, nullptr);
			for (VkDescriptorPool pool : slot.drawPools)
				vkDestroyDescriptorPool(Vk.device, pool, nullptr);
			vkDestroySemaphore(Vk.device, slot.acquired, nullptr);
		}
		vkDestroyCommandPool(Vk.device, LoosePool, nullptr);
		vkDestroySemaphore(Vk.device, Timeline, nullptr);
		Pools.reset();
		vkDestroyDevice(Vk.device, nullptr);
		if (Vk.surface != VK_NULL_HANDLE)
			vkDestroySurfaceKHR(Vk.instance, Vk.surface, nullptr);
		Destroy_Debug_Messenger(Vk.instance, Vk.debugMessenger);
		vkDestroyInstance(Vk.instance, nullptr);
	}

	bool Ready(std::string *error)
	{
		if (const char *path = std::getenv("GENERALSX_LAYER_DRAW_STATE"))
		{
			StateAudit.reset(std::fopen(path, "w"));
			if (!StateAudit)
			{
				if (error)
					*error = "could not open Vulkan draw state audit output";
				return false;
			}
			if (const char *frame = std::getenv("GENERALSX_LAYER_DRAW_STATE_FRAME"); frame && *frame)
			{
				StateAuditFilterFrames = true;
				Parse_Frame_List(frame, StateAuditFrames);
			}
		}
		Load_Debug_Functions();
		VkSemaphoreTypeCreateInfo timelineType{VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO};
		timelineType.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
		VkSemaphoreCreateInfo timelineInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		timelineInfo.pNext = &timelineType;
		if (!Check(vkCreateSemaphore(Vk.device, &timelineInfo, nullptr, &Timeline), "vkCreateSemaphore", error))
			return false;
		VkCommandPoolCreateInfo looseInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		looseInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		looseInfo.queueFamilyIndex = Vk.family;
		if (!Check(vkCreateCommandPool(Vk.device, &looseInfo, nullptr, &LoosePool), "vkCreateCommandPool", error))
			return false;
		if (!Create_Present_Objects(error))
			return false;
		for (FrameSlot &slot : Slots)
			if (!Create_Slot(slot, error))
				return false;
		if (!Create_Draw_Objects(error))
			return false;
		if (Window != nullptr)
		{
			int width = 0;
			int height = 0;
			SDL_GetWindowSizeInPixels(Window, &width, &height);
			BackbufferWidth = std::uint32_t(std::max(width, 1));
			BackbufferHeight = std::uint32_t(std::max(height, 1));
			if (!Create_Swapchain(error))
				return false;
		}
		else
		{
			Resize_Backbuffer(1, 1);
			if (Textures.find(BackbufferTextureValue) == Textures.end())
			{
				if (error)
					*error = "the offscreen backbuffer could not be created";
				return false;
			}
		}
		Capability.shaderPipelines = true;
		return true;
	}

	const Capabilities &Caps() const override { return Capability; }

	BufferId Create_Buffer(const BufferDesc &desc) override
	{
		if (desc.bytes == 0)
			return {};
		BufferEntry entry;
		if (!Make_Buffer(desc.bytes,
				VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
					VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
				VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, entry))
			return {};
		Name(VK_OBJECT_TYPE_BUFFER, std::uint64_t(entry.buffer), desc.label);
		const BufferId id{NextId++};
		Buffers[id.value] = entry;
		OwnedBytes += entry.memory.size;
		if (desc.initialData)
			Update_Buffer(id, 0, desc.initialData, desc.bytes);
		return id;
	}

	void Update_Buffer(BufferId buffer, std::uint32_t offset, const void *data, std::uint32_t bytes) override
	{
		const auto found = Buffers.find(buffer.value);
		if (found == Buffers.end() || bytes == 0 || data == nullptr || std::uint64_t(offset) + bytes > found->second.size)
			return;
		const StagedBytes staged = Stage(data, bytes);
		if (!staged)
			return;
		VkCommandBuffer commands = Upload_Commands();
		const VkBufferCopy copy{staged.offset, offset, bytes};
		vkCmdCopyBuffer(commands, staged.buffer, found->second.buffer, 1, &copy);
		Stats.uploadedBytes += bytes;
		if (!InFrame)
			++LooseUploadCount;
		Finish_Upload_Commands();
	}

	void Release_Buffer(BufferId buffer) override
	{
		const auto found = Buffers.find(buffer.value);
		if (found == Buffers.end() || Transient.count(buffer.value) != 0)
			return;
		OwnedBytes -= found->second.memory.size;
		Retire_Buffer(found->second, Pending_Value());
		Buffers.erase(found);
	}

	TextureId Create_Texture(const TextureDesc &desc) override
	{
		TextureEntry entry;
		if (!Make_Texture(desc, entry))
			return {};
		Name(VK_OBJECT_TYPE_IMAGE, std::uint64_t(entry.image), desc.label);
		const TextureId id{NextId++};
		OwnedBytes += entry.memory.size;
		Textures[id.value] = std::move(entry);
		return id;
	}

	void Upload_Texture(TextureId texture, const TextureRegion &region, const void *data, std::uint32_t rowPitch,
		std::uint32_t slicePitch) override
	{
		const TextureEntry *entry = Find_Texture(texture);
		if (entry == nullptr || data == nullptr || region.width == 0 || region.height == 0 || region.depth == 0 ||
			rowPitch == 0)
			return;
		const FormatInfo info = Format_Info(entry->desc.format);
		if (info.blockBytes == 0)
			return;
		const std::uint32_t rows = Blocks(region.height, info.blockHeight);
		const std::uint32_t imageBytes = slicePitch != 0 ? slicePitch : rowPitch * rows;
		const std::uint32_t bytes = imageBytes * region.depth;
		const StagedBytes staged = Stage(data, bytes);
		if (!staged)
			return;
		VkBufferImageCopy copy{};
		copy.bufferOffset = staged.offset;
		copy.bufferRowLength = rowPitch / info.blockBytes * info.blockWidth;
		copy.bufferImageHeight = imageBytes / rowPitch * info.blockHeight;
		copy.imageSubresource = Subresource(*entry, region);
		copy.imageOffset = Offset(*entry, region);
		copy.imageExtent = {region.width, region.height, entry->desc.kind == TextureKind::Volume ? region.depth : 1};
		VkCommandBuffer commands = Upload_Commands();
		vkCmdCopyBufferToImage(commands, staged.buffer, entry->image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
		Stats.uploadedBytes += bytes;
		if (!InFrame)
			++LooseUploadCount;
		Finish_Upload_Commands();
	}

	std::uint64_t Flush_Uploads() override
	{
		if (InFrame || LooseUploadCount == 0)
			return 0;
		Wait_Value(Flush_Loose());
		return std::exchange(LooseUploadCount, 0);
	}

	void Release_Texture(TextureId texture) override
	{
		const auto found = Textures.find(texture.value);
		if (found == Textures.end() || texture.value == BackbufferTextureValue)
			return;
		OwnedBytes -= found->second.memory.size;
		Retire_Texture(std::move(found->second), Pending_Value());
		Textures.erase(found);
	}

	SamplerId Create_Sampler(const SamplerDesc &desc) override
	{
		const SamplerKey key = Sampler_Key(desc);
		const auto found = SamplerIds.find(key);
		if (found != SamplerIds.end())
			return found->second;
		const std::uint32_t anisotropy = std::clamp<std::uint32_t>(Effective_Anisotropy(desc), 1, Capability.maxAnisotropy);
		VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
		info.magFilter = desc.magFilter == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
		info.minFilter = desc.minFilter == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
		info.mipmapMode = desc.mipFilter == MipFilter::Linear ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
		info.addressModeU = Vulkan_Address(desc.addressU, Vk.mirrorOnce);
		info.addressModeV = Vulkan_Address(desc.addressV, Vk.mirrorOnce);
		info.addressModeW = Vulkan_Address(desc.addressW, Vk.mirrorOnce);
		info.mipLodBias = std::clamp(desc.mipLodBias, -Limits.maxSamplerLodBias, Limits.maxSamplerLodBias);
		info.anisotropyEnable = anisotropy > 1 ? VK_TRUE : VK_FALSE;
		info.maxAnisotropy = float(anisotropy);
		info.minLod = desc.mipFilter == MipFilter::None ? 0.0f : desc.minLod;
		info.maxLod = desc.mipFilter == MipFilter::None ? 0.25f : desc.maxLod;
		info.borderColor = Vulkan_Border(desc.border);
		VkSampler sampler = VK_NULL_HANDLE;
		if (vkCreateSampler(Vk.device, &info, nullptr, &sampler) != VK_SUCCESS)
			return {};
		const SamplerId id{NextId++};
		Samplers[id.value] = {sampler, Uses_Linear_Filter(desc), info};
		SamplerIds[key] = id;
		return id;
	}

	ShaderId Create_Shader(const ShaderDesc &desc, std::string *error) override
	{
		return Shaders.create(Vk.device, desc, ClipDistances, error);
	}

	void Release_Shader(ShaderId shader) override { Shaders.release(Vk.device, shader); }

	VertexLayoutId Create_Vertex_Layout(const VertexLayoutDesc &desc) override
	{
		if (desc.attributeCount > MaxVertexAttributes || desc.streamCount > MaxVertexStreams)
			return {};
		const VertexLayoutId id{NextId++};
		Layouts[id.value] = desc;
		return id;
	}

	PipelineId Create_Pipeline(const PipelineDesc &desc, std::string *error) override
	{
		if (!Supports_Target_Blend(Capability, desc))
		{
			if (error)
				*error = "Vulkan float32 render targets do not support blending";
			return {};
		}
		const VulkanShaders::Shader *vertex = Shaders.find(desc.vertexShader);
		const VulkanShaders::Shader *pixel = desc.pixelShader ? Shaders.find(desc.pixelShader) : nullptr;
		const auto layout = Layouts.find(desc.vertexLayout.value);
		if (vertex == nullptr || (desc.pixelShader && pixel == nullptr) || (desc.vertexLayout && layout == Layouts.end()))
		{
			if (error)
				*error = "pipeline names a shader or vertex layout that does not exist";
			return {};
		}
		if (!Validate_Pipeline_Attachments(desc.targets, error))
			return {};
		VulkanShaders::Targets targets;
		for (std::uint32_t i = 0; i < desc.targets.colorCount && i < MaxColorTargets; ++i)
			targets.color[i] = Vulkan_Format(desc.targets.color[i]);
		targets.depth = Vulkan_Format(desc.targets.depth);
		targets.stencil = Format_Info(desc.targets.depth).stencil ? targets.depth : VK_FORMAT_UNDEFINED;
		VulkanShaders::PipelineFeatures features;
		features.depthClamp = Vk.features.depthClamp == VK_TRUE;
		features.fillModeNonSolid = Vk.features.fillModeNonSolid == VK_TRUE;
		features.defaultPointSize = Vk.maintenance5;
		PipelineEntry entry;
		if (StateAudit)
			entry.audit = std::make_unique<VulkanShaders::PipelineAudit>();
		entry.pipeline = VulkanShaders::Make_Pipeline(Vk.device, DrawLayout, desc, *vertex, pixel,
			layout == Layouts.end() ? VertexLayoutDesc{} : layout->second, targets, features, error, entry.audit.get());
		if (entry.pipeline == VK_NULL_HANDLE)
			return {};
		entry.recorded = {desc, desc.label ? desc.label : ""};
		entry.recorded.desc.label = nullptr;
		Name(VK_OBJECT_TYPE_PIPELINE, std::uint64_t(entry.pipeline), desc.label);
		entry.bindings = vertex->bindings;
		if (pixel)
			for (std::uint32_t i = 0; i < VulkanShaders::BindingCount; ++i)
				if (pixel->bindings[i] != VulkanShaders::BindingKind::Unused)
					entry.bindings[i] = pixel->bindings[i];
		const PipelineId id{NextId++};
		Pipelines.emplace(id.value, std::move(entry));
		return id;
	}

	std::uint32_t Pipeline_Cache_Size() const override { return static_cast<std::uint32_t>(Pipelines.size()); }

	PipelineId Create_Compute_Pipeline(ShaderId shaderId, std::string *error) override
	{
		const auto *shader = Shaders.find(shaderId);
		if (!shader || shader->stage != ShaderStage::Compute || !Vk.compute ||
			Limits.maxComputeWorkGroupSize[0] < ComputeThreadsPerGroup ||
			Limits.maxComputeWorkGroupInvocations < ComputeThreadsPerGroup)
		{
			if (error)
				*error = "Vulkan compute pipeline requires a compute shader and queue";
			return {};
		}
		if (!ComputeLayout && !Create_Compute_Layout(error))
			return {};
		VkComputePipelineCreateInfo info{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
		info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
		info.stage.module = shader->module;
		info.stage.pName = "main";
		info.layout = ComputeLayout;
		ComputePipelineEntry entry;
		entry.bindings = shader->bindings;
		Note_Creation("compute pipeline", "");
		if (!Check(vkCreateComputePipelines(Vk.device, VK_NULL_HANDLE, 1, &info, nullptr, &entry.pipeline),
			"compute pipeline", error))
			return {};
		const PipelineId id{NextId++};
		ComputePipelines.emplace(id.value, entry);
		return id;
	}

	void Dispatch(PipelineId id, std::span<const StorageBinding> storage,
		const UniformBinding &uniforms, std::uint32_t groups) override
	{
		const auto pipeline = ComputePipelines.find(id.value);
		if (!InFrame || Rendering || groups == 0 || groups > Limits.maxComputeWorkGroupCount[0] ||
			pipeline == ComputePipelines.end() || storage.size() > ComputeStorageSlotCount)
			return;
		constexpr std::uint32_t bindingCount = 1 + ComputeStorageSlotCount;
		std::array<VkDescriptorBufferInfo, bindingCount> buffers{};
		std::array<VkWriteDescriptorSet, bindingCount> writes{};
		if (pipeline->second.bindings[0] != VulkanShaders::BindingKind::Unused)
		{
			const auto uniform = Buffers.find(uniforms.buffer.value);
			if (uniform == Buffers.end() || uniforms.offset % Capability.uniformAlignment ||
				uniforms.offset >= uniform->second.size || uniforms.bytes > uniform->second.size - uniforms.offset ||
				uniforms.bytes > Limits.maxUniformBufferRange)
				return;
			buffers[0] = Uniform_Info(uniforms);
		}
		for (std::size_t binding = 1; binding < bindingCount; ++binding)
		{
			if (pipeline->second.bindings[binding] == VulkanShaders::BindingKind::Unused)
				continue;
			if (binding > storage.size())
				return;
			buffers[binding] = Storage_Info(storage[binding - 1]);
			if (!buffers[binding].buffer)
				return;
		}
		const VkDescriptorSet set = Allocate_Set(ComputeSetLayout);
		if (!set)
			return;
		std::uint32_t writeCount = 0;
		for (std::uint32_t binding = 0; binding < bindingCount; ++binding)
		{
			if (!buffers[binding].buffer)
				continue;
			auto &write = writes[writeCount++];
			write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			write.dstSet = set;
			write.dstBinding = binding;
			write.descriptorCount = 1;
			write.descriptorType = binding == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			write.pBufferInfo = &buffers[binding];
		}
		vkUpdateDescriptorSets(Vk.device, writeCount, writes.data(), 0, nullptr);
		Full_Barrier(Commands);
		vkCmdBindPipeline(Commands, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline->second.pipeline);
		vkCmdBindDescriptorSets(Commands, VK_PIPELINE_BIND_POINT_COMPUTE, ComputeLayout, 0, 1, &set, 0, nullptr);
		vkCmdDispatch(Commands, groups, 1, 1);
		Full_Barrier(Commands);
	}

	void Begin_Frame() override
	{
		if (InFrame)
			return;
		Flush_Loose();
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		const auto waitStart = std::chrono::steady_clock::now();
		Wait_Value(slot.value);
		WaitStats.inFlightMs +=
			std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - waitStart).count();
		AcquireSkipped = false;
		if (slot.timed)
			Read_Timestamps(slot);
		Collect(Completed_Value());
		Reset_Arena(slot.staging, FrameStagingChunksKept);
		while (!LooseArenas.empty() && LooseArenas.front().first <= Completed_Value())
		{
			Destroy_Arena(LooseArenas.front().second);
			LooseArenas.pop_front();
		}
		vkResetCommandPool(Vk.device, slot.pool, 0);
		vkResetDescriptorPool(Vk.device, slot.descriptors, 0);
		for (VkDescriptorPool pool : slot.drawPools)
			vkResetDescriptorPool(Vk.device, pool, 0);
		slot.drawPool = 0;
		InFrame = true;
		FrameStart = std::chrono::steady_clock::now();
		FirstPassSeen = false;
		Stats = {};
		Recording.sequence = 0;
		StateAuditSequence = 0;
		slot.chunk = 0;
		slot.offset = 0;
		slot.timed = false;
		Acquired = false;
		const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
			VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
		vkBeginCommandBuffer(slot.upload, &begin);
		vkBeginCommandBuffer(slot.main, &begin);
		Full_Barrier(slot.upload);
		if (Timestamps)
		{
			vkCmdResetQueryPool(slot.upload, slot.timestamps, 0, TimestampQueries);
			vkCmdWriteTimestamp2(slot.upload, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT, slot.timestamps, 0);
		}
		Full_Barrier(slot.main);
		Upload = slot.upload;
		Commands = slot.main;
	}

	void End_Frame() override
	{
		if (!InFrame)
			return;
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		End_Rendering();
		while (OpenLabels > 0)
			Pop_Label();
		LabelOnCommands.clear();
		if (Acquired)
			Layout_Barrier(Commands, SwapchainImages[AcquiredImage].texture.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL,
				VK_IMAGE_LAYOUT_PRESENT_SRC_KHR);
		if (Timestamps)
		{
			vkCmdWriteTimestamp2(Commands, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, slot.timestamps, 1);
			slot.timed = true;
		}
		vkEndCommandBuffer(Upload);
		vkEndCommandBuffer(Commands);
		const std::uint64_t value = ++Submitted;
		std::array<VkCommandBufferSubmitInfo, 2> buffers{};
		buffers[0] = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, Upload, 0};
		buffers[1] = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, Commands, 0};
		std::array<VkSemaphoreSubmitInfo, 2> signals{};
		signals[0] = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, Timeline, value, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0};
		VkSemaphoreSubmitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, slot.acquired, 0,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0};
		VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
		submit.commandBufferInfoCount = std::uint32_t(buffers.size());
		submit.pCommandBufferInfos = buffers.data();
		submit.signalSemaphoreInfoCount = 1;
		submit.pSignalSemaphoreInfos = signals.data();
		if (Acquired)
		{
			signals[1] = {VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, SwapchainImages[AcquiredImage].rendered, 0,
				VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0};
			submit.signalSemaphoreInfoCount = 2;
			submit.waitSemaphoreInfoCount = 1;
			submit.pWaitSemaphoreInfos = &wait;
		}
		vkQueueSubmit2(Vk.queue, 1, &submit, VK_NULL_HANDLE);
		slot.value = value;
		if (Acquired)
		{
			VkPresentInfoKHR present{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
			present.waitSemaphoreCount = 1;
			present.pWaitSemaphores = &SwapchainImages[AcquiredImage].rendered;
			present.swapchainCount = 1;
			present.pSwapchains = &Swapchain;
			present.pImageIndices = &AcquiredImage;
			const VkResult result = vkQueuePresentKHR(Vk.queue, &present);
			if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR)
				SwapchainStale = true;
		}
		Acquired = false;
		Upload = VK_NULL_HANDLE;
		Commands = VK_NULL_HANDLE;
		const auto frameEnd = std::chrono::steady_clock::now();
		Stats.frameSpanMilliseconds = std::chrono::duration<double, std::milli>(frameEnd - FrameStart).count();
		Stats.cpuMilliseconds =
			FirstPassSeen ? std::chrono::duration<double, std::milli>(frameEnd - FirstPassStart).count() : 0.0;
		Stats.gpuMilliseconds = GpuMilliseconds;
		Stats.ownedBytes = OwnedBytes;
		Stats.gpuAllocatedBytes = Gpu_Allocated_Bytes();
		TransientPeakBytes = std::max(TransientPeakBytes, Stats.transientBytes);
		Stats.transientHeldBytes = TransientHeldBytes;
		Stats.transientPeakBytes = TransientPeakBytes;
		Finished = Stats;
		InFrame = false;
		++FrameIndex;
	}

	std::uint64_t Frame_Index() const override { return FrameIndex; }

	TextureId Backbuffer() const override { return TextureId{BackbufferTextureValue}; }

	void Resize_Backbuffer(std::uint32_t width, std::uint32_t height) override
	{
		width = std::max<std::uint32_t>(width, 1);
		height = std::max<std::uint32_t>(height, 1);
		BackbufferWidth = width;
		BackbufferHeight = height;
		if (Window != nullptr)
		{
			SwapchainStale = true;
			return;
		}
		TextureDesc desc;
		desc.format = PixelFormat::BGRA8;
		desc.width = width;
		desc.height = height;
		desc.usage = TextureUsage::Sampled | TextureUsage::ColorTarget | TextureUsage::CopySource |
			TextureUsage::CopyDestination;
		desc.label = "backbuffer";
		TextureEntry entry;
		if (!Make_Texture(desc, entry))
			return;
		const auto previous = Textures.find(BackbufferTextureValue);
		if (previous != Textures.end())
		{
			OwnedBytes -= previous->second.memory.size;
			Retire_Texture(std::move(previous->second), Pending_Value());
		}
		OwnedBytes += entry.memory.size;
		Textures[BackbufferTextureValue] = std::move(entry);
	}

	TransientAllocation Allocate_Transient(BufferUsage usage, std::uint32_t bytes) override
	{
		const auto alignment = std::max(Capability.uniformAlignment, Capability.storageAlignment);
		if (!InFrame || bytes == 0 || bytes > UINT32_MAX - (alignment - 1) ||
			(usage == BufferUsage::Storage && bytes > Limits.maxStorageBufferRange))
			return {};
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		const std::uint32_t size = Align(bytes, alignment);
		while (slot.chunk < slot.chunks.size())
		{
			if (std::uint64_t(slot.offset) + size <= Buffers[slot.chunks[slot.chunk]].size)
				break;
			++slot.chunk;
			slot.offset = 0;
		}
		if (slot.chunk == slot.chunks.size())
		{
			BufferEntry chunk;
			if (!Make_Buffer(Transient_Chunk_Bytes(slot.chunks.size(), size),
					VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT |
						VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
					VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
					VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, chunk))
				return {};
			const std::uint32_t id = NextId++;
			Buffers[id] = chunk;
			OwnedBytes += chunk.memory.size;
			TransientHeldBytes += chunk.size;
			Transient.insert({id, true});
			slot.chunks.push_back(id);
			slot.offset = 0;
		}
		const std::uint32_t id = slot.chunks[slot.chunk];
		TransientAllocation allocation;
		allocation.buffer = BufferId{id};
		allocation.offset = slot.offset;
		allocation.cpu = static_cast<std::uint8_t *>(Buffers[id].memory.mapped) + slot.offset;
		slot.offset += size;
		Stats.transientBytes += size;
		return allocation;
	}

	void Begin_Pass(const PassDesc &desc) override
	{
		if (!InFrame)
			return;
		if (!FirstPassSeen)
		{
			FirstPassSeen = true;
			FirstPassStart = std::chrono::steady_clock::now();
		}
		End_Rendering();
		std::array<VkRenderingAttachmentInfo, MaxColorTargets> colors{};
		std::uint32_t colorCount = 0;
		TargetWidth = 0;
		TargetHeight = 0;
		for (std::uint32_t i = 0; i < desc.colorCount && i < MaxColorTargets; ++i)
		{
			const ColorAttachment &color = desc.color[i];
			TextureEntry *target = Target_Texture(color.texture);
			VkImageView view = target ? Target_View(*target, color.level, color.slice) : VK_NULL_HANDLE;
			if (view == VK_NULL_HANDLE)
				return;
			VkRenderingAttachmentInfo &attachment = colors[colorCount++];
			attachment = {VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
			attachment.imageView = view;
			attachment.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
			attachment.loadOp = Vulkan_Load(color.load);
			attachment.storeOp = Vulkan_Store(color.store);
			std::memcpy(attachment.clearValue.color.float32, color.clearColor, sizeof(color.clearColor));
			if (color.resolveTarget)
			{
				TextureEntry *resolve = Target_Texture(color.resolveTarget);
				attachment.resolveImageView = resolve ? Target_View(*resolve, 0, 0) : VK_NULL_HANDLE;
				attachment.resolveImageLayout = VK_IMAGE_LAYOUT_GENERAL;
				attachment.resolveMode =
					attachment.resolveImageView != VK_NULL_HANDLE ? VK_RESOLVE_MODE_AVERAGE_BIT : VK_RESOLVE_MODE_NONE;
			}
			Note_Target_Size(*target, color.level);
		}
		VkRenderingAttachmentInfo depth{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
		VkRenderingAttachmentInfo stencil{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
		bool hasDepth = false;
		bool hasStencil = false;
		if (desc.depth.texture)
		{
			TextureEntry *entry = Find_Texture(desc.depth.texture);
			VkImageView view = entry ? Target_View(*entry, 0, 0) : VK_NULL_HANDLE;
			if (view == VK_NULL_HANDLE)
				return;
			const FormatInfo info = Format_Info(entry->desc.format);
			const VkImageLayout layout = VK_IMAGE_LAYOUT_GENERAL;
			depth.imageView = view;
			depth.imageLayout = layout;
			depth.loadOp = Vulkan_Load(desc.depth.depthLoad);
			depth.storeOp = Vulkan_Store(desc.depth.depthStore);
			depth.clearValue.depthStencil = {desc.depth.clearDepth, desc.depth.clearStencil};
			hasDepth = true;
			if (info.stencil)
			{
				stencil.imageView = view;
				stencil.imageLayout = layout;
				stencil.loadOp = Vulkan_Load(desc.depth.stencilLoad);
				stencil.storeOp = Vulkan_Store(desc.depth.stencilStore);
				stencil.clearValue.depthStencil = {desc.depth.clearDepth, desc.depth.clearStencil};
				hasStencil = true;
			}
			Note_Target_Size(*entry, 0);
		}
		if (TargetWidth == 0 || TargetHeight == 0)
			return;
		Full_Barrier(Commands);
		VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
		rendering.renderArea = {{0, 0}, {TargetWidth, TargetHeight}};
		rendering.layerCount = 1;
		rendering.colorAttachmentCount = colorCount;
		rendering.pColorAttachments = colors.data();
		rendering.pDepthAttachment = hasDepth ? &depth : nullptr;
		rendering.pStencilAttachment = hasStencil ? &stencil : nullptr;
		vkCmdBeginRendering(Commands, &rendering);
		Rendering = true;
		RenderingLabel = Begin_Label(desc.label);
		CurrentPipeline = {};
		Begin_Draw_State();
		Recording.Begin_Pass(Recorder || StateAudit ? desc.label : nullptr, TargetWidth, TargetHeight);
		++Stats.passes;
	}

	void End_Pass() override { End_Rendering(); }

	void Set_Pipeline(PipelineId pipeline) override
	{
		if (!Rendering || pipeline.value == CurrentPipeline.value)
			return;
		const auto found = Pipelines.find(pipeline.value);
		if (found == Pipelines.end())
			return;
		vkCmdBindPipeline(Commands, VK_PIPELINE_BIND_POINT_GRAPHICS, found->second.pipeline);
		DrawSetDirty = true;
		CurrentPipeline = pipeline;
		++Stats.pipelineChanges;
	}

	void Set_Viewport(const Viewport &viewport) override
	{
		if (!Rendering)
			return;
		const VkViewport flipped{viewport.x + ViewportPixelCenterShift,
			viewport.y + ViewportPixelCenterShift + viewport.height, viewport.width, -viewport.height, viewport.minDepth,
			viewport.maxDepth};
		vkCmdSetViewport(Commands, 0, 1, &flipped);
		Recording.viewport = viewport;
	}

	void Set_Scissor(const ScissorRect &scissor) override
	{
		if (!Rendering)
			return;
		const VkRect2D rect = Clamp_Rect(scissor, TargetWidth, TargetHeight);
		vkCmdSetScissor(Commands, 0, 1, &rect);
		Recording.scissor = {rect.offset.x, rect.offset.y, rect.extent.width, rect.extent.height};
	}

	void Set_Depth_Bias(const DepthBias &bias) override
	{
		if (!Rendering)
			return;
		Recording.depthBias = bias;
		if (Vk.features.depthBiasClamp != VK_TRUE)
			Recording.depthBias.clamp = 0.0f;
		vkCmdSetDepthBias(Commands, bias.constant, Recording.depthBias.clamp, bias.slope);
	}

	void Set_Stencil_Reference(std::uint8_t reference) override
	{
		if (!Rendering)
			return;
		vkCmdSetStencilReference(Commands, VK_STENCIL_FACE_FRONT_AND_BACK, reference);
		Recording.stencilReference = reference;
	}

	void Set_Blend_Constant(const float color[4]) override
	{
		if (Rendering)
			vkCmdSetBlendConstants(Commands, color);
	}

	void Set_Vertex_Buffers(std::uint32_t firstStream, const VertexBufferBinding *bindings, std::uint32_t count) override
	{
		if (!Rendering)
			return;
		for (std::uint32_t i = 0; i < count && firstStream + i < MaxVertexStreams; ++i)
		{
			const auto found = Buffers.find(bindings[i].buffer.value);
			if (found == Buffers.end())
				continue;
			const VkDeviceSize offset = bindings[i].offset;
			vkCmdBindVertexBuffers(Commands, firstStream + i, 1, &found->second.buffer, &offset);
			Recording.vertices[firstStream + i] = bindings[i];
		}
	}

	void Set_Index_Buffer(BufferId buffer, std::uint32_t offset, IndexFormat format) override
	{
		IndexBuffer = buffer;
		IndexOffset = offset;
		Indices = format;
	}

	void Set_Uniforms(ShaderStage stage, const UniformBinding &binding) override
	{
		if (!Rendering)
			return;
		BoundUniforms[stage == ShaderStage::Vertex ? 0 : 1] = binding;
		DrawSetDirty = true;
	}

	void Set_Instance_Uniforms(ShaderStage stage, const UniformBinding &binding) override
	{
		if (!Rendering)
			return;
		BoundInstanceUniforms[stage == ShaderStage::Vertex ? 0 : 1] = binding;
		DrawSetDirty = true;
	}

	void Set_Storage(ShaderStage stage, std::uint32_t slot, const StorageBinding &binding) override
	{
		if (!Rendering || slot >= StorageSlotCount)
			return;
		BoundStorage[(stage == ShaderStage::Vertex ? 0 : StorageSlotCount) + slot] = binding;
		DrawSetDirty = true;
	}

	bool Set_Textures(ShaderStage stage, std::uint32_t firstSlot, const TextureBinding *bindings, std::uint32_t count) override
	{
		if (!Rendering)
			return false;
		TextureBinding *slots = stage == ShaderStage::Vertex ? BoundVertexTextures.data() : BoundPixelTextures.data();
		const std::uint32_t limit = stage == ShaderStage::Vertex ? MaxVertexTextures : MaxPixelTextures;
		for (std::uint32_t i = 0; i < count && firstSlot + i < limit; ++i)
		{
			const auto *texture = Find_Texture(bindings[i].texture);
			const auto sampler = Samplers.find(bindings[i].sampler.value);
			if (texture && sampler != Samplers.end() && !Supports_Texture_Filter(Capability, texture->desc.format, sampler->second.linear))
			{
				std::fprintf(stderr, "Vulkan float32 texture does not support linear filtering, slot %u\n", firstSlot + i);
				return false;
			}
			slots[firstSlot + i] = bindings[i];
			DrawSetDirty = true;
		}
		return true;
	}

	void Draw(const DrawArguments &arguments) override
	{
		if (arguments.vertexCount == 0 || !Prepare_Draw())
			return;
		vkCmdDraw(Commands, arguments.vertexCount, arguments.instanceCount, arguments.firstVertex, arguments.firstInstance);
		++Stats.draws;
		++DrawSequence;
		if (Recorder || State_Audit_Active())
		{
			DrawRecord record;
			record.drawArguments = arguments;
			Record_Draw(record);
		}
	}

	void Draw_Indexed(const DrawIndexedArguments &arguments) override
	{
		Try_Draw_Indexed(arguments);
	}

	bool Try_Draw_Indexed(const DrawIndexedArguments &arguments) override
	{
		const auto indices = Buffers.find(IndexBuffer.value);
		if (indices == Buffers.end() || arguments.indexCount == 0 || !Prepare_Draw())
			return false;
		vkCmdBindIndexBuffer(Commands, indices->second.buffer, IndexOffset,
			Indices == IndexFormat::UInt32 ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16);
		vkCmdDrawIndexed(Commands, arguments.indexCount, arguments.instanceCount, arguments.firstIndex, arguments.baseVertex,
			arguments.firstInstance);
		++Stats.draws;
		++DrawSequence;
		if (Recorder || State_Audit_Active())
		{
			DrawRecord record;
			record.indexed = true;
			record.indexBuffer = IndexBuffer;
			record.indexOffset = IndexOffset;
			record.indexFormat = Indices;
			record.arguments = arguments;
			Record_Draw(record);
		}
		return true;
	}

	void Copy_Texture(TextureId source, const TextureRegion &sourceRegion, TextureId destination,
		const TextureRegion &destinationRegion) override
	{
		if (Rendering)
			return;
		TextureEntry *from = Target_Texture(source);
		TextureEntry *to = Target_Texture(destination);
		if (from == nullptr || to == nullptr)
			return;
		VkImageCopy copy{};
		copy.srcSubresource = Subresource(*from, sourceRegion);
		copy.srcOffset = Offset(*from, sourceRegion);
		copy.dstSubresource = Subresource(*to, destinationRegion);
		copy.dstOffset = Offset(*to, destinationRegion);
		copy.extent = {sourceRegion.width, sourceRegion.height,
			from->desc.kind == TextureKind::Volume ? sourceRegion.depth : 1};
		VkCommandBuffer commands = Copy_Commands();
		vkCmdCopyImage(commands, from->image, VK_IMAGE_LAYOUT_GENERAL, to->image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
	}

	ReadbackId Read_Texture(TextureId texture, const TextureRegion &region) override
	{
		if (Rendering || region.width == 0 || region.height == 0)
			return {};
		TextureEntry *entry = Target_Texture(texture);
		if (entry == nullptr || entry->desc.samples > 1)
			return {};
		const FormatInfo info = Format_Info(entry->desc.format);
		if (info.depth)
			return Read_Depth(*entry, region);
		if (info.blockBytes == 0)
			return {};
		const std::uint32_t depth = entry->desc.kind == TextureKind::Volume ? region.depth : 1;
		if (depth == 0)
			return {};
		ReadbackEntry readback;
		readback.rowBytes = Blocks(region.width, info.blockWidth) * info.blockBytes;
		readback.rows = Blocks(region.height, info.blockHeight) * depth;
		if (!Make_Buffer(VkDeviceSize(readback.rowBytes) * readback.rows, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
				readback.staging))
			return {};
		VkBufferImageCopy copy{};
		copy.imageSubresource = Subresource(*entry, region);
		copy.imageOffset = Offset(*entry, region);
		copy.imageExtent = {region.width, region.height, depth};
		VkCommandBuffer commands = Copy_Commands();
		vkCmdCopyImageToBuffer(commands, entry->image, VK_IMAGE_LAYOUT_GENERAL, readback.staging.buffer, 1, &copy);
		Host_Barrier(commands);
		readback.value = InFrame ? Submitted + 1 : Flush_Loose();
		const ReadbackId id{NextId++};
		Readbacks[id.value] = readback;
		return id;
	}

	ReadbackId Read_Depth(const TextureEntry &entry, const TextureRegion &region)
	{
		if (entry.desc.kind != TextureKind::Texture2D || region.depth != 1 || region.slice != 0 ||
			region.level >= entry.desc.levels)
			return {};
		const std::uint32_t levelWidth = std::max(1u, entry.desc.width >> region.level);
		const std::uint32_t levelHeight = std::max(1u, entry.desc.height >> region.level);
		if (std::uint64_t(region.x) + region.width > levelWidth || std::uint64_t(region.y) + region.height > levelHeight)
			return {};
		ReadbackEntry readback;
		readback.depthFormat = entry.format;
		readback.width = region.width;
		readback.rowBytes = region.width * (entry.format == VK_FORMAT_D16_UNORM ? 2u : 4u);
		readback.rows = region.height;
		if (!Make_Buffer(VkDeviceSize(readback.rowBytes) * readback.rows, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
				readback.staging))
			return {};
		VkBufferImageCopy copy{};
		copy.imageSubresource = Subresource(entry, region);
		copy.imageOffset = Offset(entry, region);
		copy.imageExtent = {region.width, region.height, 1};
		VkCommandBuffer commands = Copy_Commands();
		vkCmdCopyImageToBuffer(commands, entry.image, VK_IMAGE_LAYOUT_GENERAL, readback.staging.buffer, 1, &copy);
		Host_Barrier(commands);
		readback.value = InFrame ? Submitted + 1 : Flush_Loose();
		const ReadbackId id{NextId++};
		Readbacks[id.value] = readback;
		return id;
	}

	static float Depth_Value(VkFormat format, const std::uint8_t *texel)
	{
		if (format == VK_FORMAT_D16_UNORM)
		{
			std::uint16_t value = 0;
			std::memcpy(&value, texel, sizeof(value));
			return float(value) / 65535.0f;
		}
		std::uint32_t word = 0;
		std::memcpy(&word, texel, sizeof(word));
		if (format == VK_FORMAT_D24_UNORM_S8_UINT || format == VK_FORMAT_X8_D24_UNORM_PACK32)
			return float(word & 0xFFFFFFu) / 16777215.0f;
		float value = 0.0f;
		std::memcpy(&value, &word, sizeof(value));
		return value;
	}

	bool Copy_Buffer(BufferId source, BufferId destination, std::uint32_t bytes) override
	{
		const auto from = Buffers.find(source.value), to = Buffers.find(destination.value);
		if (Rendering || from == Buffers.end() || to == Buffers.end() || source.value == destination.value ||
			bytes == 0 || bytes > from->second.size || bytes > to->second.size)
			return false;
		const VkBufferCopy copy{0, 0, bytes};
		vkCmdCopyBuffer(Copy_Commands(), from->second.buffer, to->second.buffer, 1, &copy);
		return true;
	}

	ReadbackId Read_Buffer(BufferId buffer, std::uint32_t offset, std::uint32_t bytes) override
	{
		const auto found = Buffers.find(buffer.value);
		if (Rendering || found == Buffers.end() || bytes == 0 || std::uint64_t(offset) + bytes > found->second.size)
			return {};
		ReadbackEntry readback;
		readback.rowBytes = bytes;
		readback.rows = 1;
		if (!Make_Buffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, VK_MEMORY_PROPERTY_HOST_CACHED_BIT,
				readback.staging))
			return {};
		VkCommandBuffer commands = Copy_Commands();
		const VkBufferCopy copy{offset, 0, bytes};
		vkCmdCopyBuffer(commands, found->second.buffer, readback.staging.buffer, 1, &copy);
		Host_Barrier(commands);
		readback.value = InFrame ? Submitted + 1 : Flush_Loose();
		const ReadbackId id{NextId++};
		Readbacks[id.value] = readback;
		return id;
	}

	bool Readback_Ready(ReadbackId readback) const override
	{
		const auto found = Readbacks.find(readback.value);
		return found != Readbacks.end() && Completed_Value() >= found->second.value;
	}

	bool Take_Readback(ReadbackId readback, void *destination, std::uint32_t rowPitch) override
	{
		const auto found = Readbacks.find(readback.value);
		if (found == Readbacks.end() || Completed_Value() < found->second.value)
			return false;
		const ReadbackEntry &entry = found->second;
		const auto *source = static_cast<const std::uint8_t *>(entry.staging.memory.mapped);
		auto *target = static_cast<std::uint8_t *>(destination);
		const std::uint32_t texelBytes = entry.depthFormat == VK_FORMAT_D16_UNORM ? 2u : 4u;
		for (std::uint32_t row = 0; row < entry.rows; ++row)
		{
			const std::uint8_t *line = source + std::size_t(row) * entry.rowBytes;
			std::uint8_t *out = target + std::size_t(row) * rowPitch;
			if (entry.depthFormat == VK_FORMAT_UNDEFINED)
			{
				std::memcpy(out, line, entry.rowBytes);
				continue;
			}
			for (std::uint32_t x = 0; x < entry.width; ++x)
			{
				const float value = Depth_Value(entry.depthFormat, line + std::size_t(x) * texelBytes);
				std::memcpy(out + std::size_t(x) * sizeof(value), &value, sizeof(value));
			}
		}
		Destroy_Buffer(found->second.staging);
		Readbacks.erase(found);
		return true;
	}

	void Present_Texture(const PresentDesc &desc) override
	{
		if (!InFrame)
			return;
		TextureEntry *source = Find_Texture(desc.source);
		if (source == nullptr || source->sampled == VK_NULL_HANDLE)
			return;
		End_Rendering();
		TextureEntry *target = Target_Texture(Backbuffer());
		VkImageView view = target ? Target_View(*target, 0, 0) : VK_NULL_HANDLE;
		if (view == VK_NULL_HANDLE)
			return;
		VkPipeline pipeline = Present_Pipeline(target->format);
		if (pipeline == VK_NULL_HANDLE)
			return;
		const std::uint32_t useRamp = desc.gammaRamp != nullptr ? 1 : 0;
		if (useRamp)
			Load_Ramp(desc.gammaRamp);
		const std::uint32_t width = target->desc.width;
		const std::uint32_t height = target->desc.height;
		Full_Barrier(Commands);
		VkRenderingAttachmentInfo attachment{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
		attachment.imageView = view;
		attachment.imageLayout = VK_IMAGE_LAYOUT_GENERAL;
		attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
		attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		std::memcpy(attachment.clearValue.color.float32, desc.clearColor, sizeof(desc.clearColor));
		VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
		rendering.renderArea = {{0, 0}, {width, height}};
		rendering.layerCount = 1;
		rendering.colorAttachmentCount = 1;
		rendering.pColorAttachments = &attachment;
		vkCmdBeginRendering(Commands, &rendering);
		const bool label = Begin_Label("present");
		const VkRect2D scissor = Clamp_Rect(desc.destination, width, height);
		if (scissor.extent.width > 0 && scissor.extent.height > 0)
		{
			const bool exact = scissor.extent.width == source->desc.width && scissor.extent.height == source->desc.height;
			VkDescriptorSet set = Present_Set(*source, exact);
			if (set != VK_NULL_HANDLE)
			{
				const VkViewport viewport{float(desc.destination.x), float(desc.destination.y), float(desc.destination.width),
					float(desc.destination.height), 0.0f, 1.0f};
				vkCmdBindPipeline(Commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
				vkCmdSetViewport(Commands, 0, 1, &viewport);
				vkCmdSetScissor(Commands, 0, 1, &scissor);
				vkCmdBindDescriptorSets(Commands, VK_PIPELINE_BIND_POINT_GRAPHICS, PresentLayout, 0, 1, &set, 0, nullptr);
				vkCmdPushConstants(Commands, PresentLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(useRamp), &useRamp);
				vkCmdDraw(Commands, 3, 1, 0, 0);
				if (State_Audit_Active())
					Record_Present_Audit(*source, *target, viewport, scissor, useRamp);
			}
		}
		if (label)
			End_Label(Commands);
		vkCmdEndRendering(Commands);
		++Stats.passes;
	}

	void Push_Label(const char *label) override
	{
		const bool recorded = InFrame && Begin_Label(label ? label : "");
		LabelOnCommands.push_back(recorded);
		if (Recorder)
			Recording.labels.emplace_back(label ? label : "");
		if (recorded)
			++OpenLabels;
	}

	void Pop_Label() override
	{
		if (LabelOnCommands.empty())
			return;
		const bool recorded = LabelOnCommands.back();
		LabelOnCommands.pop_back();
		if (!Recording.labels.empty())
			Recording.labels.pop_back();
		if (recorded && InFrame)
		{
			End_Label(Commands);
			--OpenLabels;
		}
	}

	void Set_Recorder(DrawRecorder *recorder) override
	{
		Recorder = recorder;
		if (!Recorder)
			Recording.labels.clear();
	}

	const FrameStats &Last_Frame_Stats() const override { return Finished; }

private:
	struct SwapchainImage
	{
		TextureEntry texture;
		VkSemaphore rendered = VK_NULL_HANDLE;
	};

	struct PipelineEntry
	{
		VkPipeline pipeline = VK_NULL_HANDLE;
		VulkanShaders::BindingKinds bindings{};
		RecordedPipeline recorded;
		std::unique_ptr<VulkanShaders::PipelineAudit> audit;
	};

	struct ComputePipelineEntry
	{
		VkPipeline pipeline = VK_NULL_HANDLE;
		VulkanShaders::BindingKinds bindings{};
	};

	bool State_Audit_Active() const
	{
		if (!StateAudit)
			return false;
		if (!StateAuditFilterFrames)
			return true;
		for (const FrameRange &range : StateAuditFrames)
			if (DrawAuditFrame >= range.first && DrawAuditFrame <= range.last)
				return true;
		return false;
	}

	void Audit_Text(const char *text)
	{
		std::fputc('"', StateAudit.get());
		for (const auto *c = reinterpret_cast<const unsigned char *>(text); *c; ++c)
		{
			if (*c == '"' || *c == '\\')
				std::fputc('\\', StateAudit.get());
			if (*c < 32)
				std::fprintf(StateAudit.get(), "\\u%04x", unsigned(*c));
			else
				std::fputc(*c, StateAudit.get());
		}
		std::fputc('"', StateAudit.get());
	}

	void Audit_Bytes(const void *data, std::size_t bytes)
	{
		if (!data)
		{
			std::fputs("null", StateAudit.get());
			return;
		}
		std::fputc('"', StateAudit.get());
		const auto *raw = static_cast<const std::uint8_t *>(data);
		for (std::size_t i = 0; i < bytes; ++i)
			std::fprintf(StateAudit.get(), "%02x", unsigned(raw[i]));
		std::fputc('"', StateAudit.get());
	}

	void Record_Present_Audit(const TextureEntry &source, const TextureEntry &target, const VkViewport &viewport,
		const VkRect2D &scissor, std::uint32_t useRamp)
	{
		auto *file = StateAudit.get();
		std::fprintf(file, "{\"frame\":%u,\"sequence\":%u,\"label\":\"present\",\"state\":{"
			"\"sourceFormat\":%u,\"swapchainFormat\":%u,\"colorSpace\":%u,\"gammaEnabled\":%u,"
			"\"viewport\":[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g],\"scissor\":[%d,%d,%u,%u],\"gammaRamp\":",
			DrawAuditFrame, StateAuditSequence++, unsigned(source.format), unsigned(target.format),
			unsigned(SwapchainColorSpace), useRamp, viewport.x, viewport.y, viewport.width, viewport.height,
			viewport.minDepth, viewport.maxDepth, scissor.offset.x, scissor.offset.y,
			scissor.extent.width, scissor.extent.height);
		Audit_Bytes(useRamp ? LoadedRamp.data() : nullptr, sizeof(LoadedRamp));
		std::fputs("}}\n", file);
	}

	void Record_State_Audit(const DrawRecord &record, const PipelineEntry &entry)
	{
		auto *file = StateAudit.get();
		const auto &state = *entry.audit;
		const auto &blend = state.blend;
		const auto &depth = state.depthStencil;
		const auto bias = state.raster.depthBiasEnable ? Recording.depthBias : DepthBias{};
		const auto &viewport = Recording.viewport;
		const auto &scissor = Recording.scissor;
		std::fprintf(file, "{\"frame\":%u,\"sequence\":%u,\"label\":",
			DrawAuditFrame, StateAuditSequence++);
		Audit_Text(entry.recorded.label.c_str());
		std::fprintf(file, ",\"elements\":%u,\"state\":{"
			"\"target\":{\"colorFormat\":%u,\"depthFormat\":%u,\"samples\":%u},"
			"\"topology\":%u,\"cull\":%u,\"frontFace\":%u,"
			"\"viewport\":[%.9g,%.9g,%.9g,%.9g,%.9g,%.9g],\"scissor\":[%d,%d,%u,%u],"
			"\"blend\":{\"enabled\":%u,\"colorSource\":%u,\"colorDestination\":%u,\"colorOp\":%u,"
			"\"alphaSource\":%u,\"alphaDestination\":%u,\"alphaOp\":%u,\"writeMask\":%u},"
			"\"depth\":{\"test\":%u,\"write\":%u,\"compare\":%u,"
			"\"bias\":{\"constant\":%.9g,\"slope\":%.9g,\"clamp\":%.9g}},"
			"\"stencil\":{\"test\":%u,\"reference\":%u",
			record.indexed ? record.arguments.indexCount : record.drawArguments.vertexCount,
			unsigned(state.targets.color[0]), unsigned(state.targets.depth), unsigned(state.multisample.rasterizationSamples),
			unsigned(state.topology), unsigned(state.raster.cullMode), unsigned(state.raster.frontFace),
			viewport.x + ViewportPixelCenterShift, viewport.y + ViewportPixelCenterShift + viewport.height,
			viewport.width, -viewport.height, viewport.minDepth, viewport.maxDepth,
			scissor.x, scissor.y, scissor.width, scissor.height,
			unsigned(blend.blendEnable), unsigned(blend.srcColorBlendFactor), unsigned(blend.dstColorBlendFactor),
			unsigned(blend.colorBlendOp), unsigned(blend.srcAlphaBlendFactor), unsigned(blend.dstAlphaBlendFactor),
			unsigned(blend.alphaBlendOp), unsigned(blend.colorWriteMask), unsigned(depth.depthTestEnable),
			unsigned(depth.depthWriteEnable), unsigned(depth.depthCompareOp), bias.constant, bias.slope, bias.clamp,
			unsigned(depth.stencilTestEnable), unsigned(Recording.stencilReference));
		for (const bool front : {true, false})
		{
			const auto &stencil = front ? depth.front : depth.back;
			std::fprintf(file, ",\"%s\":[%u,%u,%u,%u,%u,%u]", front ? "front" : "back",
				unsigned(stencil.failOp), unsigned(stencil.passOp), unsigned(stencil.depthFailOp),
				unsigned(stencil.compareOp), stencil.compareMask, stencil.writeMask);
		}
		std::fputs("},\"layout\":[", file);
		for (std::uint32_t i = 0; i < state.attributeCount; ++i)
		{
			const auto &attribute = state.attributes[i];
			std::fprintf(file, "%s[%u,%u,%u,%u]", i ? "," : "",
				attribute.location, attribute.binding, unsigned(attribute.format), attribute.offset);
		}
		std::fputs("],\"push\":\"\",\"uniformBytes\":{", file);
		for (std::uint32_t stage = 0; stage < BoundUniforms.size(); ++stage)
		{
			std::fputs(stage == 0 ? "\"vertex\":" : ",\"pixel\":", file);
			const auto &bound = BoundUniforms[stage];
			const auto buffer = Buffers.find(bound.buffer.value);
			const auto range = Uniform_Info(bound);
			const void *bytes = buffer != Buffers.end() && buffer->second.memory.mapped &&
				range.buffer == buffer->second.buffer
				? static_cast<const std::uint8_t *>(buffer->second.memory.mapped) + range.offset : nullptr;
			Audit_Bytes(bytes, range.range);
		}
		std::fputs("},\"textures\":[", file);
		bool first = true;
		for (std::uint32_t binding = VulkanShaders::PixelTextureBinding; binding < entry.bindings.size(); ++binding)
		{
			const auto kind = entry.bindings[binding];
			if (kind < VulkanShaders::BindingKind::Texture2D)
				continue;
			const bool vertex = binding >= VulkanShaders::VertexTextureBinding;
			const auto slot = binding - (vertex ? VulkanShaders::VertexTextureBinding : VulkanShaders::PixelTextureBinding);
			const TextureBinding bound = vertex
				? (slot < BoundVertexTextures.size() ? BoundVertexTextures[slot] : TextureBinding{})
				: BoundPixelTextures[slot];
			const auto *texture = Find_Texture(bound.texture);
			const auto descriptor = Texture_Info(binding, kind);
			const auto sampler = Samplers.find(bound.sampler.value);
			const auto &sampled = texture && descriptor.imageView == texture->sampled
				? *texture : EmptyTextures[std::size_t(kind) - std::size_t(VulkanShaders::BindingKind::Texture2D)];
			std::fprintf(file, "%s{\"stage\":\"%s\",\"slot\":%u,\"format\":%u,\"sampler\":",
				first ? "" : ",", vertex ? "vertex" : "pixel", slot, unsigned(sampled.format));
			first = false;
			if (sampler != Samplers.end())
			{
				const auto &s = sampler->second.audit;
				std::fprintf(file, "{\"min\":%u,\"mag\":%u,\"mip\":%u,\"address\":[%u,%u,%u],"
					"\"lod\":[%.9g,%.9g,%.9g],\"anisotropy\":%.9g}",
					unsigned(s.minFilter), unsigned(s.magFilter), unsigned(s.mipmapMode),
					unsigned(s.addressModeU), unsigned(s.addressModeV), unsigned(s.addressModeW),
					s.minLod, s.maxLod, s.mipLodBias, s.maxAnisotropy);
			}
			else
				std::fputs("null", file);
			std::fputc('}', file);
		}
		std::fputs("]}}\n", file);
	}

	void Record_Draw(DrawRecord record)
	{
		record.pipeline = CurrentPipeline;
		const auto &entry = Pipelines.at(CurrentPipeline.value);
		if (State_Audit_Active())
			Record_State_Audit(record, entry);
		if (!Recorder)
			return;
		const auto &pipeline = entry.recorded;
		const auto layout = Layouts.find(pipeline.desc.vertexLayout.value);
		Recording.Emit(*Recorder, record, pipeline, layout == Layouts.end() ? nullptr : &layout->second,
			BoundVertexTextures.data(), BoundPixelTextures.data(), BoundUniforms,
			[this](BufferId id, std::uint32_t offset, std::uint32_t bytes) -> const void * {
				if (bytes == 0 || Transient.count(id.value) == 0)
					return nullptr;
				const auto found = Buffers.find(id.value);
				if (found == Buffers.end() || !found->second.memory.mapped ||
					offset >= found->second.size || bytes > found->second.size - offset)
					return nullptr;
				return static_cast<const std::uint8_t *>(found->second.memory.mapped) + offset;
			});
	}

	bool Make_Internal_Buffer(BufferEntry &entry, const void *data, std::uint32_t bytes)
	{
		if (!Make_Buffer(bytes,
				VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
				VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, entry))
			return false;
		const StagedBytes staged = Stage(data, bytes);
		if (!staged)
			return false;
		VkCommandBuffer commands = Upload_Commands();
		const VkBufferCopy copy{staged.offset, 0, bytes};
		vkCmdCopyBuffer(commands, staged.buffer, entry.buffer, 1, &copy);
		Finish_Upload_Commands();
		return true;
	}

	bool Create_Draw_Objects(std::string *error)
	{
		DrawSetLayout = VulkanShaders::Make_Set_Layout(Vk.device);
		if (DrawSetLayout == VK_NULL_HANDLE)
		{
			if (error)
				*error = "the draw descriptor set layout could not be created";
			return false;
		}
		VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		layout.setLayoutCount = 1;
		layout.pSetLayouts = &DrawSetLayout;
		if (!Check(vkCreatePipelineLayout(Vk.device, &layout, nullptr, &DrawLayout), "draw pipeline layout", error))
			return false;
		const std::vector<std::uint8_t> zeros(EmptyUniformBytes, 0);
		if (!Make_Internal_Buffer(MissingAttributes, VulkanShaders::MissingAttribute, sizeof(VulkanShaders::MissingAttribute)) ||
			!Make_Internal_Buffer(EmptyUniforms, zeros.data(), EmptyUniformBytes))
		{
			if (error)
				*error = "the draw fallback buffers could not be created";
			return false;
		}
		const std::array<TextureKind, 3> kinds{TextureKind::Texture2D, TextureKind::Cube, TextureKind::Volume};
		for (std::size_t i = 0; i < kinds.size(); ++i)
		{
			TextureDesc desc;
			desc.kind = kinds[i];
			desc.format = PixelFormat::BGRA8;
			const TextureId id = Create_Texture(desc);
			const auto found = Textures.find(id.value);
			if (!id || found == Textures.end())
			{
				if (error)
					*error = "the empty fallback textures could not be created";
				return false;
			}
			const std::uint32_t texel = 0;
			TextureRegion region;
			region.width = 1;
			region.height = 1;
			region.depth = 1;
			for (region.slice = 0; region.slice < (kinds[i] == TextureKind::Cube ? 6u : 1u); ++region.slice)
				Upload_Texture(id, region, &texel, sizeof(texel), 0);
			OwnedBytes -= found->second.memory.size;
			EmptyTextures[i] = std::move(found->second);
			Textures.erase(found);
		}
		return true;
	}

	bool Create_Compute_Layout(std::string *error)
	{
		std::array<VkDescriptorSetLayoutBinding, 1 + ComputeStorageSlotCount> bindings{};
		for (std::uint32_t binding = 0; binding < bindings.size(); ++binding)
			bindings[binding] = {binding, binding == 0 ? VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER :
				VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
		VkDescriptorSetLayoutCreateInfo descriptors{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		descriptors.bindingCount = std::uint32_t(bindings.size());
		descriptors.pBindings = bindings.data();
		if (!Check(vkCreateDescriptorSetLayout(Vk.device, &descriptors, nullptr, &ComputeSetLayout),
			"compute descriptor set layout", error))
			return false;
		VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		layout.setLayoutCount = 1;
		layout.pSetLayouts = &ComputeSetLayout;
		if (Check(vkCreatePipelineLayout(Vk.device, &layout, nullptr, &ComputeLayout),
			"compute pipeline layout", error))
			return true;
		vkDestroyDescriptorSetLayout(Vk.device, ComputeSetLayout, nullptr);
		ComputeSetLayout = VK_NULL_HANDLE;
		return false;
	}

	VkDescriptorSet Allocate_Set(VkDescriptorSetLayout layout)
	{
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		for (;;)
		{
			const bool fresh = slot.drawPool == slot.drawPools.size();
			if (fresh)
			{
				const std::array<VkDescriptorPoolSize, 3> sizes{
					VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, DrawSetsPerPool * 4},
					VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, DrawSetsPerPool * 2 * StorageSlotCount},
					VkDescriptorPoolSize{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
						DrawSetsPerPool * (VulkanShaders::VertexInstanceBinding - VulkanShaders::PixelTextureBinding)}};
				VkDescriptorPoolCreateInfo info{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
				info.maxSets = DrawSetsPerPool;
				info.poolSizeCount = std::uint32_t(sizes.size());
				info.pPoolSizes = sizes.data();
				VkDescriptorPool pool = VK_NULL_HANDLE;
				if (vkCreateDescriptorPool(Vk.device, &info, nullptr, &pool) != VK_SUCCESS)
					return VK_NULL_HANDLE;
				slot.drawPools.push_back(pool);
			}
			VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
			allocate.descriptorPool = slot.drawPools[slot.drawPool];
			allocate.descriptorSetCount = 1;
			allocate.pSetLayouts = &layout;
			VkDescriptorSet set = VK_NULL_HANDLE;
			if (vkAllocateDescriptorSets(Vk.device, &allocate, &set) == VK_SUCCESS)
				return set;
			if (fresh)
				return VK_NULL_HANDLE;
			++slot.drawPool;
		}
	}

	VkDescriptorBufferInfo Uniform_Info(const UniformBinding &binding) const
	{
		const auto found = Buffers.find(binding.buffer.value);
		if (found == Buffers.end() || binding.offset >= found->second.size)
			return {EmptyUniforms.buffer, 0, EmptyUniformBytes};
		const VkDeviceSize available = found->second.size - binding.offset;
		const VkDeviceSize range = std::min<VkDeviceSize>(
			{binding.bytes != 0 ? VkDeviceSize(binding.bytes) : available, available, VkDeviceSize(Limits.maxUniformBufferRange)});
		return {found->second.buffer, binding.offset, range};
	}

	VkDescriptorBufferInfo Storage_Info(const StorageBinding &binding) const
	{
		const auto found = Buffers.find(binding.buffer.value);
		if (found == Buffers.end() || binding.offset % Capability.storageAlignment || binding.offset >= found->second.size)
			return {};
		const VkDeviceSize available = found->second.size - binding.offset;
		const VkDeviceSize range = binding.bytes ? binding.bytes : available;
		if (range > available || range > Limits.maxStorageBufferRange)
			return {};
		return {found->second.buffer, binding.offset, range};
	}

	VkDescriptorImageInfo Texture_Info(std::uint32_t binding, VulkanShaders::BindingKind kind)
	{
		const bool vertexSlot = binding >= VulkanShaders::VertexTextureBinding;
		const std::uint32_t slot =
			binding - (vertexSlot ? VulkanShaders::VertexTextureBinding : VulkanShaders::PixelTextureBinding);
		TextureBinding bound;
		if (vertexSlot ? slot < MaxVertexTextures : slot < MaxPixelTextures)
			bound = vertexSlot ? BoundVertexTextures[slot] : BoundPixelTextures[slot];
		const std::size_t emptyIndex = std::size_t(kind) - std::size_t(VulkanShaders::BindingKind::Texture2D);
		const TextureEntry *texture = bound.texture ? Find_Texture(bound.texture) : nullptr;
		const bool matches = texture != nullptr && texture->sampled != VK_NULL_HANDLE &&
			std::size_t(texture->desc.kind) == emptyIndex;
		const auto sampler = Samplers.find(bound.sampler.value);
		return {sampler == Samplers.end() ? PresentNearest : sampler->second.state,
			matches ? texture->sampled : EmptyTextures[emptyIndex].sampled, VK_IMAGE_LAYOUT_GENERAL};
	}

	bool Prepare_Draw()
	{
		const auto found = Pipelines.find(CurrentPipeline.value);
		if (!Rendering || found == Pipelines.end())
			return false;
		if (!DrawSetDirty)
			return true;
		std::array<VkDescriptorBufferInfo, 2 * StorageSlotCount> storage{};
		for (std::size_t slot = 0; slot < storage.size(); ++slot)
		{
			if (found->second.bindings[VulkanShaders::VertexStorageBinding + slot] != VulkanShaders::BindingKind::Storage)
				continue;
			storage[slot] = Storage_Info(BoundStorage[slot]);
			if (storage[slot].buffer == VK_NULL_HANDLE)
				return false;
		}
		VkDescriptorSet set = Allocate_Set(DrawSetLayout);
		if (set == VK_NULL_HANDLE)
			return false;
		std::array<VkDescriptorBufferInfo, 4> buffers{};
		std::array<VkDescriptorImageInfo, VulkanShaders::BindingCount> images{};
		std::array<VkWriteDescriptorSet, VulkanShaders::BindingCount> writes{};
		std::uint32_t count = 0;
		for (std::uint32_t binding = 0; binding < VulkanShaders::BindingCount; ++binding)
		{
			const VulkanShaders::BindingKind kind = found->second.bindings[binding];
			if (kind == VulkanShaders::BindingKind::Unused)
				continue;
			VkWriteDescriptorSet &write = writes[count++];
			write = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			write.dstSet = set;
			write.dstBinding = binding;
			write.descriptorCount = 1;
			if (kind == VulkanShaders::BindingKind::Uniforms)
			{
				const std::size_t stage = binding == VulkanShaders::VertexUniformBinding ? 0 : 1;
				buffers[stage] = Uniform_Info(BoundUniforms[stage]);
				write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
				write.pBufferInfo = &buffers[stage];
			}
			else if (kind == VulkanShaders::BindingKind::InstanceUniforms)
			{
				const std::size_t stage = binding == VulkanShaders::VertexInstanceBinding ? 0 : 1;
				buffers[2 + stage] = Uniform_Info(BoundInstanceUniforms[stage]);
				write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
				write.pBufferInfo = &buffers[2 + stage];
			}
			else if (kind == VulkanShaders::BindingKind::Storage)
			{
				write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
				write.pBufferInfo = &storage[binding - VulkanShaders::VertexStorageBinding];
			}
			else
			{
				images[binding] = Texture_Info(binding, kind);
				write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
				write.pImageInfo = &images[binding];
			}
		}
		vkUpdateDescriptorSets(Vk.device, count, writes.data(), 0, nullptr);
		vkCmdBindDescriptorSets(Commands, VK_PIPELINE_BIND_POINT_GRAPHICS, DrawLayout, 0, 1, &set, 0, nullptr);
		DrawSetDirty = false;
		return true;
	}

	void Begin_Draw_State()
	{
		const VkDeviceSize zero = 0;
		vkCmdBindVertexBuffers(Commands, VulkanShaders::MissingAttributeBinding, 1, &MissingAttributes.buffer, &zero);
		const VkViewport viewport{0.0f, float(TargetHeight), float(TargetWidth), -float(TargetHeight), 0.0f, 1.0f};
		vkCmdSetViewport(Commands, 0, 1, &viewport);
		const VkRect2D scissor{{0, 0}, {TargetWidth, TargetHeight}};
		vkCmdSetScissor(Commands, 0, 1, &scissor);
		vkCmdSetDepthBias(Commands, 0.0f, 0.0f, 0.0f);
		vkCmdSetStencilReference(Commands, VK_STENCIL_FACE_FRONT_AND_BACK, 0);
		const float blendConstant[4] = {0.0f, 0.0f, 0.0f, 0.0f};
		vkCmdSetBlendConstants(Commands, blendConstant);
		BoundUniforms = {};
		BoundInstanceUniforms = {};
		BoundStorage = {};
		BoundVertexTextures = {};
		BoundPixelTextures = {};
		DrawSetDirty = true;
	}

	bool Check(VkResult result, const char *what, std::string *error)
	{
		if (result == VK_SUCCESS)
			return true;
		if (error)
			*error = Vulkan_Error(what, result);
		return false;
	}

	bool Format_Has(VkFormat format, VkFormatFeatureFlags features) const
	{
		VkFormatProperties properties{};
		vkGetPhysicalDeviceFormatProperties(Vk.physical, format, &properties);
		return (properties.optimalTilingFeatures & features) == features;
	}

	bool Depth_Format_Supported(VkFormat format) const
	{
		return Format_Has(format, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
	}

	static VkFormatFeatureFlags Required_Features(VkImageUsageFlags usage)
	{
		VkFormatFeatureFlags features = 0;
		if ((usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT) != 0)
			features |= VK_FORMAT_FEATURE_TRANSFER_SRC_BIT;
		if ((usage & VK_IMAGE_USAGE_TRANSFER_DST_BIT) != 0)
			features |= VK_FORMAT_FEATURE_TRANSFER_DST_BIT;
		if ((usage & VK_IMAGE_USAGE_SAMPLED_BIT) != 0)
			features |= VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
		if ((usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) != 0)
			features |= VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT;
		if ((usage & VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT) != 0)
			features |= VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT;
		return features;
	}

	bool Validate_Pipeline_Attachments(const TargetFormats &targets, std::string *error) const
	{
		VkSampleCountFlags supportedSamples = Limits.framebufferNoAttachmentsSampleCounts;
		if (targets.colorCount || targets.depth != PixelFormat::Undefined)
			supportedSamples = VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT |
				VK_SAMPLE_COUNT_8_BIT | VK_SAMPLE_COUNT_16_BIT | VK_SAMPLE_COUNT_32_BIT | VK_SAMPLE_COUNT_64_BIT;
		for (std::uint32_t i = 0; i < targets.colorCount && i < MaxColorTargets; ++i)
		{
			const auto format = Vulkan_Format(targets.color[i]);
			if (format == VK_FORMAT_UNDEFINED || Format_Info(targets.color[i]).depth ||
				!Format_Has(format, VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT))
			{
				if (error)
					*error = "unsupported Vulkan pipeline color attachment format at slot " + std::to_string(i);
				return false;
			}
			supportedSamples &= Limits.framebufferColorSampleCounts &
				Image_Sample_Counts(format, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, 0);
		}
		if (targets.depth != PixelFormat::Undefined)
		{
			const auto depth = Format_Info(targets.depth);
			const auto format = Vulkan_Format(targets.depth);
			if (format == VK_FORMAT_UNDEFINED || !depth.depth ||
				!Format_Has(format, VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT))
			{
				if (error)
					*error = "unsupported Vulkan pipeline depth attachment format";
				return false;
			}
			supportedSamples &= Limits.framebufferDepthSampleCounts &
				Image_Sample_Counts(format, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, 0);
			if (depth.stencil)
				supportedSamples &= Limits.framebufferStencilSampleCounts;
		}
		const auto samples = targets.samples;
		if (samples == 0 || (samples & (samples - 1)) != 0 || (supportedSamples & samples) == 0)
		{
			if (error)
				*error = "unsupported Vulkan pipeline sample count for the attachment formats";
			return false;
		}
		return true;
	}

	VkSampleCountFlags Image_Sample_Counts(VkFormat format, VkImageUsageFlags usage,
		VkSampleCountFlags unavailable = VK_SAMPLE_COUNT_1_BIT) const
	{
		VkImageFormatProperties properties{};
		if (vkGetPhysicalDeviceImageFormatProperties(Vk.physical, format, VK_IMAGE_TYPE_2D, VK_IMAGE_TILING_OPTIMAL, usage, 0,
				&properties) != VK_SUCCESS)
			return unavailable;
		return properties.sampleCounts;
	}

	std::uint32_t Target_Sample_Counts() const
	{
		constexpr VkImageUsageFlags Copies = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		VkSampleCountFlags counts = Limits.framebufferColorSampleCounts & Limits.framebufferDepthSampleCounts &
			Limits.framebufferStencilSampleCounts;
		counts &= Image_Sample_Counts(VK_FORMAT_B8G8R8A8_UNORM, Copies | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT);
		const VkImageUsageFlags depthUsage = Copies | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		counts &= Image_Sample_Counts(VK_FORMAT_D32_SFLOAT, depthUsage);
		if (Capability.depth24Stencil8)
			counts &= Image_Sample_Counts(VK_FORMAT_D24_UNORM_S8_UINT, depthUsage);
		else if (Capability.depth32FloatStencil8)
			counts &= Image_Sample_Counts(VK_FORMAT_D32_SFLOAT_S8_UINT, depthUsage);
		return std::uint32_t(counts & (VK_SAMPLE_COUNT_1_BIT | VK_SAMPLE_COUNT_2_BIT | VK_SAMPLE_COUNT_4_BIT |
			VK_SAMPLE_COUNT_8_BIT)) | 1u;
	}

	bool Find_Memory_Type(std::uint32_t bits, VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred,
		std::uint32_t &index) const
	{
		for (int pass = 0; pass < 2; ++pass)
		{
			const VkMemoryPropertyFlags wanted = pass == 0 ? required | preferred : required;
			for (std::uint32_t i = 0; i < Memory.memoryTypeCount; ++i)
				if ((bits & (1u << i)) != 0 && (Memory.memoryTypes[i].propertyFlags & wanted) == wanted)
				{
					index = i;
					return true;
				}
		}
		return false;
	}

	bool Create_Block(std::uint32_t type, std::uint64_t bytes, std::uint64_t &handle)
	{
		VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
		info.allocationSize = bytes;
		info.memoryTypeIndex = type;
		MemoryBlock block;
		if (vkAllocateMemory(Vk.device, &info, nullptr, &block.memory) != VK_SUCCESS)
			return false;
		if ((Memory.memoryTypes[type].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT) != 0 &&
			vkMapMemory(Vk.device, block.memory, 0, VK_WHOLE_SIZE, 0, &block.mapped) != VK_SUCCESS)
		{
			vkFreeMemory(Vk.device, block.memory, nullptr);
			return false;
		}
		handle = NextBlock++;
		MemoryBlocks[handle] = block;
		return true;
	}

	void Destroy_Block(std::uint64_t handle)
	{
		const auto found = MemoryBlocks.find(handle);
		if (found == MemoryBlocks.end())
			return;
		if (found->second.mapped != nullptr)
			vkUnmapMemory(Vk.device, found->second.memory);
		vkFreeMemory(Vk.device, found->second.memory, nullptr);
		MemoryBlocks.erase(found);
	}

	bool Allocate(const VkMemoryRequirements &requirements, VkMemoryPropertyFlags required, VkMemoryPropertyFlags preferred,
		ResourceTiling tiling, Allocation &allocation)
	{
		std::uint32_t type = 0;
		if (!Find_Memory_Type(requirements.memoryTypeBits, required, preferred, type))
			return false;
		const PoolAllocation pool = Pools->Allocate(type, tiling, requirements.size, std::max<VkDeviceSize>(requirements.alignment, 1));
		if (!pool)
			return false;
		const MemoryBlock &block = MemoryBlocks[pool.block];
		allocation.pool = pool;
		allocation.memory = block.memory;
		allocation.offset = pool.offset;
		allocation.size = requirements.size;
		allocation.mapped = block.mapped != nullptr ? static_cast<std::uint8_t *>(block.mapped) + pool.offset : nullptr;
		return true;
	}

	void Release(Allocation &allocation)
	{
		if (allocation.pool)
			Pools->Free(allocation.pool);
		allocation = {};
	}

	bool Make_Buffer(VkDeviceSize bytes, VkBufferUsageFlags usage, VkMemoryPropertyFlags required,
		VkMemoryPropertyFlags preferred, BufferEntry &entry)
	{
		VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
		info.size = bytes;
		info.usage = usage;
		info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		if (vkCreateBuffer(Vk.device, &info, nullptr, &entry.buffer) != VK_SUCCESS)
			return false;
		VkMemoryRequirements requirements{};
		vkGetBufferMemoryRequirements(Vk.device, entry.buffer, &requirements);
		if (!Allocate(requirements, required, preferred, ResourceTiling::Linear, entry.memory) ||
			vkBindBufferMemory(Vk.device, entry.buffer, entry.memory.memory, entry.memory.offset) != VK_SUCCESS)
		{
			Destroy_Buffer(entry);
			return false;
		}
		entry.size = bytes;
		return true;
	}

	StagedBytes Stage(const void *data, std::uint32_t bytes)
	{
		StagingArena &arena = InFrame ? Slots[FrameIndex % FramesInFlight].staging : Loose_Arena();
		const VkDeviceSize size = (VkDeviceSize(bytes) + StagingAlignment - 1) / StagingAlignment * StagingAlignment;
		while (arena.chunk < arena.chunks.size() && arena.offset + size > arena.chunks[arena.chunk].size)
		{
			++arena.chunk;
			arena.offset = 0;
		}
		if (arena.chunk == arena.chunks.size())
		{
			BufferEntry chunk;
			if (!Make_Buffer(std::max(StagingChunkBytes, size), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
					VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0, chunk))
				return {};
			OwnedBytes += chunk.memory.size;
			arena.chunks.push_back(chunk);
			arena.offset = 0;
		}
		BufferEntry &chunk = arena.chunks[arena.chunk];
		std::memcpy(static_cast<std::uint8_t *>(chunk.memory.mapped) + arena.offset, data, bytes);
		const StagedBytes staged{chunk.buffer, arena.offset};
		arena.offset += size;
		arena.used += size;
		return staged;
	}

	void Reset_Arena(StagingArena &arena, std::size_t kept)
	{
		std::size_t standard = 0;
		for (auto chunk = arena.chunks.begin(); chunk != arena.chunks.end();)
		{
			if (chunk->size <= StagingChunkBytes && standard < kept)
			{
				++standard;
				++chunk;
				continue;
			}
			OwnedBytes -= chunk->memory.size;
			Destroy_Buffer(*chunk);
			chunk = arena.chunks.erase(chunk);
		}
		arena.chunk = 0;
		arena.offset = 0;
		arena.used = 0;
	}

	void Destroy_Arena(StagingArena &arena)
	{
		for (BufferEntry &chunk : arena.chunks)
		{
			OwnedBytes -= chunk.memory.size;
			Destroy_Buffer(chunk);
		}
		arena = {};
	}

	bool Make_Texture(const TextureDesc &desc, TextureEntry &entry)
	{
		const VkFormat format = Vulkan_Format(desc.format);
		if (format == VK_FORMAT_UNDEFINED || desc.width == 0 || desc.height == 0 || desc.levels == 0)
			return false;
		const FormatInfo info = Format_Info(desc.format);
		VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		image.imageType = desc.kind == TextureKind::Volume ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
		image.format = format;
		image.extent = {desc.width, desc.height, desc.kind == TextureKind::Volume ? std::max<std::uint32_t>(desc.depth, 1) : 1};
		image.mipLevels = desc.levels;
		image.arrayLayers = desc.kind == TextureKind::Cube ? 6 : 1;
		image.samples = VkSampleCountFlagBits(desc.kind == TextureKind::Texture2D ? std::max<std::uint32_t>(desc.samples, 1) : 1);
		image.tiling = VK_IMAGE_TILING_OPTIMAL;
		image.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		if (Has_Usage(desc.usage, TextureUsage::Sampled))
			image.usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
		if (Has_Usage(desc.usage, TextureUsage::ColorTarget) && !info.depth)
			image.usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
		if (info.depth && (Has_Usage(desc.usage, TextureUsage::DepthTarget) || Has_Usage(desc.usage, TextureUsage::ColorTarget)))
			image.usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
		image.flags = desc.kind == TextureKind::Cube ? VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT : 0;
		image.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		if (!Format_Has(format, Required_Features(image.usage)))
			return false;
		VkImageFormatProperties limits{};
		if (vkGetPhysicalDeviceImageFormatProperties(Vk.physical, format, image.imageType, image.tiling, image.usage,
				image.flags, &limits) != VK_SUCCESS)
			return false;
		if (desc.width > limits.maxExtent.width || desc.height > limits.maxExtent.height ||
			desc.levels > limits.maxMipLevels || (limits.sampleCounts & image.samples) == 0)
			return false;
		if (vkCreateImage(Vk.device, &image, nullptr, &entry.image) != VK_SUCCESS)
			return false;
		VkMemoryRequirements requirements{};
		vkGetImageMemoryRequirements(Vk.device, entry.image, &requirements);
		if (!Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, ResourceTiling::Optimal, entry.memory) ||
			vkBindImageMemory(Vk.device, entry.image, entry.memory.memory, entry.memory.offset) != VK_SUCCESS)
		{
			Destroy_Texture(entry);
			return false;
		}
		entry.desc = desc;
		entry.format = format;
		if (Has_Usage(desc.usage, TextureUsage::Sampled))
		{
			VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
			view.image = entry.image;
			view.viewType = desc.kind == TextureKind::Cube ? VK_IMAGE_VIEW_TYPE_CUBE :
				desc.kind == TextureKind::Volume ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
			view.format = format;
			view.components = Sampled_Swizzle(desc.format);
			view.subresourceRange = {info.depth ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : VkImageAspectFlags(VK_IMAGE_ASPECT_COLOR_BIT),
				0, desc.levels, 0, image.arrayLayers};
			if (vkCreateImageView(Vk.device, &view, nullptr, &entry.sampled) != VK_SUCCESS)
			{
				Destroy_Texture(entry);
				return false;
			}
		}
		Layout_Barrier(Upload_Commands(), entry.image, Format_Aspects(desc.format), VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_GENERAL);
		return true;
	}

	void Destroy_Buffer(BufferEntry &entry)
	{
		if (entry.buffer != VK_NULL_HANDLE)
			vkDestroyBuffer(Vk.device, entry.buffer, nullptr);
		Release(entry.memory);
		entry = {};
	}

	void Destroy_Texture(TextureEntry &entry)
	{
		for (auto &view : entry.targets)
			vkDestroyImageView(Vk.device, view.second, nullptr);
		entry.targets.clear();
		if (entry.sampled != VK_NULL_HANDLE)
			vkDestroyImageView(Vk.device, entry.sampled, nullptr);
		if (entry.image != VK_NULL_HANDLE)
			vkDestroyImage(Vk.device, entry.image, nullptr);
		Release(entry.memory);
		entry = {};
	}

	void Retire_Buffer(BufferEntry entry, std::uint64_t value)
	{
		RetiredObjects.push_back({value, [this, entry]() mutable { Destroy_Buffer(entry); }});
	}

	void Retire_Texture(TextureEntry entry, std::uint64_t value)
	{
		auto shared = std::make_shared<TextureEntry>(std::move(entry));
		RetiredObjects.push_back({value, [this, shared]() { Destroy_Texture(*shared); }});
	}

	void Collect(std::uint64_t completed)
	{
		while (!RetiredObjects.empty() && RetiredObjects.front().value <= completed)
		{
			RetiredObjects.front().release();
			RetiredObjects.pop_front();
		}
	}

	std::uint64_t Completed_Value() const
	{
		std::uint64_t value = 0;
		vkGetSemaphoreCounterValue(Vk.device, Timeline, &value);
		return value;
	}

	std::uint64_t Pending_Value() const
	{
		return InFrame || LooseCommands != VK_NULL_HANDLE ? Submitted + 1 : Submitted;
	}

	void Wait_Value(std::uint64_t value)
	{
		if (value == 0)
			return;
		VkSemaphoreWaitInfo wait{VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO};
		wait.semaphoreCount = 1;
		wait.pSemaphores = &Timeline;
		wait.pValues = &value;
		vkWaitSemaphores(Vk.device, &wait, UINT64_MAX);
	}

	VkCommandBuffer Loose_Commands()
	{
		if (LooseCommands != VK_NULL_HANDLE)
			return LooseCommands;
		VkCommandBufferAllocateInfo info{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		info.commandPool = LoosePool;
		info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		info.commandBufferCount = 1;
		vkAllocateCommandBuffers(Vk.device, &info, &LooseCommands);
		const VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, nullptr,
			VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
		vkBeginCommandBuffer(LooseCommands, &begin);
		if (LooseArenas.size() >= LooseArenasInFlight)
			Wait_Value(LooseArenas.front().first);
		if (!LooseArenas.empty() && LooseArenas.front().first <= Completed_Value())
		{
			LooseStaging = std::move(LooseArenas.front().second);
			LooseArenas.pop_front();
			Reset_Arena(LooseStaging, LooseStagingChunksKept);
		}
		return LooseCommands;
	}

	StagingArena &Loose_Arena()
	{
		Loose_Commands();
		return LooseStaging;
	}

	std::uint64_t Flush_Loose()
	{
		if (LooseCommands == VK_NULL_HANDLE)
			return Submitted;
		vkEndCommandBuffer(LooseCommands);
		const std::uint64_t value = ++Submitted;
		VkCommandBufferSubmitInfo buffer{VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO, nullptr, LooseCommands, 0};
		VkSemaphoreSubmitInfo signal{VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO, nullptr, Timeline, value,
			VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, 0};
		VkSubmitInfo2 submit{VK_STRUCTURE_TYPE_SUBMIT_INFO_2};
		submit.commandBufferInfoCount = 1;
		submit.pCommandBufferInfos = &buffer;
		submit.signalSemaphoreInfoCount = 1;
		submit.pSignalSemaphoreInfos = &signal;
		vkQueueSubmit2(Vk.queue, 1, &submit, VK_NULL_HANDLE);
		VkDevice device = Vk.device;
		VkCommandPool pool = LoosePool;
		VkCommandBuffer commands = LooseCommands;
		RetiredObjects.push_back({value, [device, pool, commands]() { vkFreeCommandBuffers(device, pool, 1, &commands); }});
		LooseCommands = VK_NULL_HANDLE;
		LooseArenas.emplace_back(value, std::move(LooseStaging));
		LooseStaging = {};
		Collect(Completed_Value());
		return value;
	}

	VkCommandBuffer Upload_Commands()
	{
		VkCommandBuffer commands = InFrame ? Upload : Loose_Commands();
		Full_Barrier(commands);
		return commands;
	}

	void Finish_Upload_Commands()
	{
		if (!InFrame && LooseStaging.used >= LooseFlushBytes)
			Flush_Loose();
	}

	VkCommandBuffer Copy_Commands()
	{
		VkCommandBuffer commands = InFrame ? Commands : Loose_Commands();
		Full_Barrier(commands);
		return commands;
	}

	TextureEntry *Find_Texture(TextureId texture)
	{
		const auto found = Textures.find(texture.value);
		return found == Textures.end() ? nullptr : &found->second;
	}

	TextureEntry *Target_Texture(TextureId texture)
	{
		if (texture.value == BackbufferTextureValue && Window != nullptr)
			return Acquire_Backbuffer();
		return Find_Texture(texture);
	}

	VkImageView Target_View(TextureEntry &entry, std::uint32_t level, std::uint32_t slice)
	{
		const auto key = std::make_pair(level, slice);
		const auto found = entry.targets.find(key);
		if (found != entry.targets.end())
			return found->second;
		if (level >= entry.desc.levels || entry.desc.kind == TextureKind::Volume)
			return VK_NULL_HANDLE;
		VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		view.image = entry.image;
		view.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view.format = entry.format;
		view.subresourceRange = {Format_Aspects(entry.desc.format), level, 1, slice, 1};
		VkImageView created = VK_NULL_HANDLE;
		if (vkCreateImageView(Vk.device, &view, nullptr, &created) != VK_SUCCESS)
			return VK_NULL_HANDLE;
		entry.targets[key] = created;
		return created;
	}

	void Note_Target_Size(const TextureEntry &entry, std::uint32_t level)
	{
		TargetWidth = std::max<std::uint32_t>(1, entry.desc.width >> level);
		TargetHeight = std::max<std::uint32_t>(1, entry.desc.height >> level);
	}

	VkImageSubresourceLayers Subresource(const TextureEntry &entry, const TextureRegion &region) const
	{
		const FormatInfo info = Format_Info(entry.desc.format);
		const VkImageAspectFlags aspects = info.depth ? VkImageAspectFlags(VK_IMAGE_ASPECT_DEPTH_BIT) : VkImageAspectFlags(VK_IMAGE_ASPECT_COLOR_BIT);
		return {aspects, region.level, entry.desc.kind == TextureKind::Volume ? 0 : region.slice, 1};
	}

	VkOffset3D Offset(const TextureEntry &entry, const TextureRegion &region) const
	{
		return {std::int32_t(region.x), std::int32_t(region.y),
			entry.desc.kind == TextureKind::Volume ? std::int32_t(region.z) : 0};
	}

	static VkRect2D Clamp_Rect(const ScissorRect &rect, std::uint32_t width, std::uint32_t height)
	{
		const std::int64_t left = std::clamp<std::int64_t>(rect.x, 0, width);
		const std::int64_t top = std::clamp<std::int64_t>(rect.y, 0, height);
		const std::int64_t right = std::clamp<std::int64_t>(std::int64_t(rect.x) + rect.width, left, width);
		const std::int64_t bottom = std::clamp<std::int64_t>(std::int64_t(rect.y) + rect.height, top, height);
		return {{std::int32_t(left), std::int32_t(top)}, {std::uint32_t(right - left), std::uint32_t(bottom - top)}};
	}

	void End_Rendering()
	{
		if (!Rendering)
			return;
		if (RenderingLabel)
			End_Label(Commands);
		RenderingLabel = false;
		vkCmdEndRendering(Commands);
		Rendering = false;
	}

	bool Begin_Label(const char *label)
	{
		if (!Vk.debugUtils || label == nullptr || Commands == VK_NULL_HANDLE)
			return false;
		VkDebugUtilsLabelEXT info{VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT};
		info.pLabelName = label;
		BeginLabel(Commands, &info);
		return true;
	}

	void End_Label(VkCommandBuffer commands) { EndLabel(commands); }

	void Name(VkObjectType type, std::uint64_t handle, const char *label)
	{
		if (!Vk.debugUtils || label == nullptr || SetName == nullptr)
			return;
		VkDebugUtilsObjectNameInfoEXT info{VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT};
		info.objectType = type;
		info.objectHandle = handle;
		info.pObjectName = label;
		SetName(Vk.device, &info);
	}

	std::uint64_t Gpu_Allocated_Bytes() const
	{
		if (!Vk.memoryBudget || HostMemoryDevice)
			return OwnedBytes;
		VkPhysicalDeviceMemoryBudgetPropertiesEXT budget{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT};
		VkPhysicalDeviceMemoryProperties2 properties{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2};
		properties.pNext = &budget;
		vkGetPhysicalDeviceMemoryProperties2(Vk.physical, &properties);
		std::uint64_t used = 0;
		for (std::uint32_t i = 0; i < properties.memoryProperties.memoryHeapCount; ++i)
			used += budget.heapUsage[i];
		return used;
	}

	void Read_Timestamps(FrameSlot &slot)
	{
		std::array<std::uint64_t, TimestampQueries> ticks{};
		if (vkGetQueryPoolResults(Vk.device, slot.timestamps, 0, TimestampQueries, sizeof(ticks), ticks.data(),
				sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT) == VK_SUCCESS &&
			ticks[1] >= ticks[0])
			GpuMilliseconds = double(ticks[1] - ticks[0]) * double(Limits.timestampPeriod) / 1.0e6;
	}

	bool Create_Slot(FrameSlot &slot, std::string *error)
	{
		VkCommandPoolCreateInfo pool{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
		pool.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
		pool.queueFamilyIndex = Vk.family;
		if (!Check(vkCreateCommandPool(Vk.device, &pool, nullptr, &slot.pool), "vkCreateCommandPool", error))
			return false;
		std::array<VkCommandBuffer, 2> buffers{};
		VkCommandBufferAllocateInfo allocate{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
		allocate.commandPool = slot.pool;
		allocate.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocate.commandBufferCount = 2;
		if (!Check(vkAllocateCommandBuffers(Vk.device, &allocate, buffers.data()), "vkAllocateCommandBuffers", error))
			return false;
		slot.upload = buffers[0];
		slot.main = buffers[1];
		VkQueryPoolCreateInfo queries{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
		queries.queryType = VK_QUERY_TYPE_TIMESTAMP;
		queries.queryCount = TimestampQueries;
		if (!Check(vkCreateQueryPool(Vk.device, &queries, nullptr, &slot.timestamps), "vkCreateQueryPool", error))
			return false;
		const VkDescriptorPoolSize size{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, PresentSetsPerFrame * 2};
		VkDescriptorPoolCreateInfo descriptors{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
		descriptors.maxSets = PresentSetsPerFrame;
		descriptors.poolSizeCount = 1;
		descriptors.pPoolSizes = &size;
		if (!Check(vkCreateDescriptorPool(Vk.device, &descriptors, nullptr, &slot.descriptors), "vkCreateDescriptorPool", error))
			return false;
		VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
		return Check(vkCreateSemaphore(Vk.device, &semaphore, nullptr, &slot.acquired), "vkCreateSemaphore", error);
	}

	bool Create_Present_Objects(std::string *error)
	{
		VkShaderModuleCreateInfo vertex{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
		vertex.codeSize = sizeof(VulkanPresentVert);
		vertex.pCode = VulkanPresentVert;
		VkShaderModuleCreateInfo fragment{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
		fragment.codeSize = sizeof(VulkanPresentFrag);
		fragment.pCode = VulkanPresentFrag;
		if (!Check(vkCreateShaderModule(Vk.device, &vertex, nullptr, &PresentVertex), "present vertex shader", error) ||
			!Check(vkCreateShaderModule(Vk.device, &fragment, nullptr, &PresentFragment), "present fragment shader", error))
			return false;
		std::array<VkDescriptorSetLayoutBinding, 2> bindings{};
		for (std::uint32_t i = 0; i < bindings.size(); ++i)
			bindings[i] = {i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
		VkDescriptorSetLayoutCreateInfo setLayout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
		setLayout.bindingCount = std::uint32_t(bindings.size());
		setLayout.pBindings = bindings.data();
		if (!Check(vkCreateDescriptorSetLayout(Vk.device, &setLayout, nullptr, &PresentSetLayout), "present set layout", error))
			return false;
		const VkPushConstantRange constants{VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(std::uint32_t)};
		VkPipelineLayoutCreateInfo layout{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
		layout.setLayoutCount = 1;
		layout.pSetLayouts = &PresentSetLayout;
		layout.pushConstantRangeCount = 1;
		layout.pPushConstantRanges = &constants;
		if (!Check(vkCreatePipelineLayout(Vk.device, &layout, nullptr, &PresentLayout), "present pipeline layout", error))
			return false;
		VkSamplerCreateInfo sampler{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
		sampler.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler.maxLod = 0.25f;
		sampler.magFilter = VK_FILTER_NEAREST;
		sampler.minFilter = VK_FILTER_NEAREST;
		if (!Check(vkCreateSampler(Vk.device, &sampler, nullptr, &PresentNearest), "present sampler", error))
			return false;
		sampler.magFilter = VK_FILTER_LINEAR;
		sampler.minFilter = VK_FILTER_LINEAR;
		if (!Check(vkCreateSampler(Vk.device, &sampler, nullptr, &PresentLinear), "present sampler", error))
			return false;
		return Make_Ramp_Texture(error);
	}

	void Load_Debug_Functions()
	{
		if (!Vk.debugUtils)
			return;
		BeginLabel = reinterpret_cast<PFN_vkCmdBeginDebugUtilsLabelEXT>(
			vkGetInstanceProcAddr(Vk.instance, "vkCmdBeginDebugUtilsLabelEXT"));
		EndLabel = reinterpret_cast<PFN_vkCmdEndDebugUtilsLabelEXT>(
			vkGetInstanceProcAddr(Vk.instance, "vkCmdEndDebugUtilsLabelEXT"));
		SetName = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
			vkGetInstanceProcAddr(Vk.instance, "vkSetDebugUtilsObjectNameEXT"));
		if (BeginLabel == nullptr || EndLabel == nullptr)
			Vk.debugUtils = false;
	}

	bool Make_Ramp_Texture(std::string *error)
	{
		VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		image.imageType = VK_IMAGE_TYPE_2D;
		image.format = VK_FORMAT_R16G16B16A16_UNORM;
		image.extent = {PresentRampEntries, 1, 1};
		image.mipLevels = 1;
		image.arrayLayers = 1;
		image.samples = VK_SAMPLE_COUNT_1_BIT;
		image.tiling = VK_IMAGE_TILING_OPTIMAL;
		image.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
		if (!Check(vkCreateImage(Vk.device, &image, nullptr, &RampTexture.image), "gamma ramp image", error))
			return false;
		VkMemoryRequirements requirements{};
		vkGetImageMemoryRequirements(Vk.device, RampTexture.image, &requirements);
		if (!Allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0, ResourceTiling::Optimal, RampTexture.memory))
		{
			if (error)
				*error = "no memory for the gamma ramp";
			return false;
		}
		if (!Check(vkBindImageMemory(Vk.device, RampTexture.image, RampTexture.memory.memory, RampTexture.memory.offset),
				"gamma ramp memory", error))
			return false;
		VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		view.image = RampTexture.image;
		view.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view.format = image.format;
		view.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
		if (!Check(vkCreateImageView(Vk.device, &view, nullptr, &RampTexture.sampled), "gamma ramp view", error))
			return false;
		RampTexture.desc.width = PresentRampEntries;
		RampTexture.format = image.format;
		Layout_Barrier(Upload_Commands(), RampTexture.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
			VK_IMAGE_LAYOUT_GENERAL);
		return true;
	}

	VkPipeline Present_Pipeline(VkFormat format)
	{
		const auto found = PresentPipelines.find(format);
		if (found != PresentPipelines.end())
			return found->second;
		std::array<VkPipelineShaderStageCreateInfo, 2> stages{};
		stages[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
		stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
		stages[0].module = PresentVertex;
		stages[0].pName = "main";
		stages[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
		stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		stages[1].module = PresentFragment;
		stages[1].pName = "main";
		VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
		VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
		assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		VkPipelineViewportStateCreateInfo viewport{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
		viewport.viewportCount = 1;
		viewport.scissorCount = 1;
		VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
		raster.polygonMode = VK_POLYGON_MODE_FILL;
		raster.cullMode = VK_CULL_MODE_NONE;
		raster.frontFace = VK_FRONT_FACE_CLOCKWISE;
		raster.lineWidth = 1.0f;
		VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
		multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
		VkPipelineColorBlendAttachmentState blendTarget{};
		blendTarget.colorWriteMask =
			VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
		VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
		blend.attachmentCount = 1;
		blend.pAttachments = &blendTarget;
		const std::array<VkDynamicState, 2> dynamicStates{VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
		VkPipelineDynamicStateCreateInfo dynamic{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
		dynamic.dynamicStateCount = std::uint32_t(dynamicStates.size());
		dynamic.pDynamicStates = dynamicStates.data();
		VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
		rendering.colorAttachmentCount = 1;
		rendering.pColorAttachmentFormats = &format;
		VkGraphicsPipelineCreateInfo info{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
		info.pNext = &rendering;
		info.stageCount = std::uint32_t(stages.size());
		info.pStages = stages.data();
		info.pVertexInputState = &vertexInput;
		info.pInputAssemblyState = &assembly;
		info.pViewportState = &viewport;
		info.pRasterizationState = &raster;
		info.pMultisampleState = &multisample;
		info.pColorBlendState = &blend;
		info.pDynamicState = &dynamic;
		info.layout = PresentLayout;
		VkPipeline pipeline = VK_NULL_HANDLE;
		if (vkCreateGraphicsPipelines(Vk.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline) != VK_SUCCESS)
			pipeline = VK_NULL_HANDLE;
		PresentPipelines[format] = pipeline;
		return pipeline;
	}

	VkDescriptorSet Present_Set(const TextureEntry &source, bool exact)
	{
		FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
		VkDescriptorSetAllocateInfo allocate{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
		allocate.descriptorPool = slot.descriptors;
		allocate.descriptorSetCount = 1;
		allocate.pSetLayouts = &PresentSetLayout;
		VkDescriptorSet set = VK_NULL_HANDLE;
		if (vkAllocateDescriptorSets(Vk.device, &allocate, &set) != VK_SUCCESS)
			return VK_NULL_HANDLE;
		const std::array<VkDescriptorImageInfo, 2> images{
			VkDescriptorImageInfo{exact ? PresentNearest : PresentLinear, source.sampled, VK_IMAGE_LAYOUT_GENERAL},
			VkDescriptorImageInfo{PresentLinear, RampTexture.sampled, VK_IMAGE_LAYOUT_GENERAL}};
		std::array<VkWriteDescriptorSet, 2> writes{};
		for (std::uint32_t i = 0; i < writes.size(); ++i)
		{
			writes[i] = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
			writes[i].dstSet = set;
			writes[i].dstBinding = i;
			writes[i].descriptorCount = 1;
			writes[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[i].pImageInfo = &images[i];
		}
		vkUpdateDescriptorSets(Vk.device, std::uint32_t(writes.size()), writes.data(), 0, nullptr);
		return set;
	}

	void Load_Ramp(const std::uint16_t *ramp)
	{
		std::array<std::uint16_t, PresentRampEntries * 4> texels{};
		for (std::uint32_t i = 0; i < PresentRampEntries; ++i)
		{
			texels[i * 4 + 0] = ramp[i];
			texels[i * 4 + 1] = ramp[PresentRampEntries + i];
			texels[i * 4 + 2] = ramp[PresentRampEntries * 2 + i];
			texels[i * 4 + 3] = 0xFFFF;
		}
		if (RampLoaded && texels == LoadedRamp)
			return;
		const StagedBytes staged = Stage(texels.data(), sizeof(texels));
		if (!staged)
			return;
		LoadedRamp = texels;
		RampLoaded = true;
		VkBufferImageCopy copy{};
		copy.bufferOffset = staged.offset;
		copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		copy.imageExtent = {PresentRampEntries, 1, 1};
		vkCmdCopyBufferToImage(Upload_Commands(), staged.buffer, RampTexture.image, VK_IMAGE_LAYOUT_GENERAL, 1, &copy);
	}

	bool Create_Swapchain(std::string *error)
	{
		VkSurfaceCapabilitiesKHR surface{};
		if (!Check(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(Vk.physical, Vk.surface, &surface), "surface capabilities",
				error))
			return false;
		std::uint32_t formatCount = 0;
		vkGetPhysicalDeviceSurfaceFormatsKHR(Vk.physical, Vk.surface, &formatCount, nullptr);
		std::vector<VkSurfaceFormatKHR> formats(formatCount);
		vkGetPhysicalDeviceSurfaceFormatsKHR(Vk.physical, Vk.surface, &formatCount, formats.data());
		if (formats.empty())
		{
			if (error)
				*error = "the window surface offers no formats";
			return false;
		}
		VkSurfaceFormatKHR chosen = formats[0];
		for (const VkSurfaceFormatKHR &format : formats)
			if (format.format == VK_FORMAT_B8G8R8A8_UNORM && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
				chosen = format;
		VkExtent2D extent = surface.currentExtent;
		if (extent.width == UINT32_MAX)
			extent = {std::clamp(BackbufferWidth, surface.minImageExtent.width, surface.maxImageExtent.width),
				std::clamp(BackbufferHeight, surface.minImageExtent.height, surface.maxImageExtent.height)};
		if (extent.width == 0 || extent.height == 0)
			return true;
		std::uint32_t images = std::max<std::uint32_t>(surface.minImageCount + 1, FramesInFlight + 1);
		if (surface.maxImageCount != 0)
			images = std::min(images, surface.maxImageCount);
		VkSwapchainCreateInfoKHR info{VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR};
		info.surface = Vk.surface;
		info.minImageCount = images;
		info.imageFormat = chosen.format;
		info.imageColorSpace = chosen.colorSpace;
		SwapchainColorSpace = chosen.colorSpace;
		info.imageExtent = extent;
		info.imageArrayLayers = 1;
		info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
			(surface.supportedUsageFlags & (VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT));
		info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		info.preTransform = surface.currentTransform;
		info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		for (std::uint32_t bit = 1; bit != 0 && (surface.supportedCompositeAlpha & VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR) == 0; bit <<= 1)
			if ((surface.supportedCompositeAlpha & bit) != 0)
			{
				info.compositeAlpha = VkCompositeAlphaFlagBitsKHR(bit);
				break;
			}
		info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
		info.clipped = VK_TRUE;
		info.oldSwapchain = Swapchain;
		VkSwapchainKHR created = VK_NULL_HANDLE;
		const VkResult result = vkCreateSwapchainKHR(Vk.device, &info, nullptr, &created);
		Destroy_Swapchain();
		if (!Check(result, "vkCreateSwapchainKHR", error))
			return false;
		Swapchain = created;
		std::uint32_t count = 0;
		vkGetSwapchainImagesKHR(Vk.device, Swapchain, &count, nullptr);
		std::vector<VkImage> handles(count);
		vkGetSwapchainImagesKHR(Vk.device, Swapchain, &count, handles.data());
		SwapchainImages.resize(count);
		for (std::uint32_t i = 0; i < count; ++i)
		{
			SwapchainImage &image = SwapchainImages[i];
			image.texture.image = handles[i];
			image.texture.desc.format = PixelFormat::BGRA8;
			image.texture.desc.width = extent.width;
			image.texture.desc.height = extent.height;
			image.texture.desc.usage = TextureUsage::ColorTarget | TextureUsage::CopySource;
			image.texture.format = chosen.format;
			VkSemaphoreCreateInfo semaphore{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
			vkCreateSemaphore(Vk.device, &semaphore, nullptr, &image.rendered);
		}
		BackbufferWidth = extent.width;
		BackbufferHeight = extent.height;
		SwapchainStale = false;
		return true;
	}

	void Destroy_Swapchain()
	{
		if (Swapchain == VK_NULL_HANDLE)
			return;
		vkDeviceWaitIdle(Vk.device);
		for (SwapchainImage &image : SwapchainImages)
		{
			for (auto &view : image.texture.targets)
				vkDestroyImageView(Vk.device, view.second, nullptr);
			vkDestroySemaphore(Vk.device, image.rendered, nullptr);
		}
		SwapchainImages.clear();
		vkDestroySwapchainKHR(Vk.device, Swapchain, nullptr);
		Swapchain = VK_NULL_HANDLE;
	}

	TextureEntry *Skip_Acquire()
	{
		AcquireSkipped = true;
		++WaitStats.skippedFrames;
		return nullptr;
	}

	FrameWaitStats Take_Frame_Wait_Stats() override
	{
		const FrameWaitStats taken = WaitStats;
		WaitStats = {};
		return taken;
	}

	TextureEntry *Acquire_Backbuffer()
	{
		if (Acquired)
			return &SwapchainImages[AcquiredImage].texture;
		if (!InFrame || AcquireSkipped)
			return nullptr;
		if (Window_Minimized())
			return Skip_Acquire();
		for (int attempt = 0; attempt < 2; ++attempt)
		{
			if ((SwapchainStale || Swapchain == VK_NULL_HANDLE) && !Create_Swapchain(nullptr))
				return nullptr;
			if (Swapchain == VK_NULL_HANDLE)
				return Skip_Acquire();
			FrameSlot &slot = Slots[FrameIndex % FramesInFlight];
			const auto acquireStart = std::chrono::steady_clock::now();
			const VkResult result = vkAcquireNextImageKHR(
				Vk.device, Swapchain, AcquireTimeoutNanoseconds, slot.acquired, VK_NULL_HANDLE, &AcquiredImage);
			WaitStats.acquireMs +=
				std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - acquireStart).count();
			if (result == VK_ERROR_OUT_OF_DATE_KHR)
			{
				SwapchainStale = true;
				continue;
			}
			if (result == VK_TIMEOUT || result == VK_NOT_READY)
				return Skip_Acquire();
			if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR)
				return nullptr;
			if (result == VK_SUBOPTIMAL_KHR)
				SwapchainStale = true;
			Acquired = true;
			Layout_Barrier(Commands, SwapchainImages[AcquiredImage].texture.image, VK_IMAGE_ASPECT_COLOR_BIT,
				VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
			return &SwapchainImages[AcquiredImage].texture;
		}
		return nullptr;
	}

	static constexpr std::uint64_t AcquireTimeoutNanoseconds = 100000000;

	Context Vk;
	SDL_Window *Window = nullptr;
	FrameWaitStats WaitStats;
	bool AcquireSkipped = false;
	VkPhysicalDeviceMemoryProperties Memory{};
	VkPhysicalDeviceLimits Limits{};
	Capabilities Capability;
	bool Timestamps = false;
	bool HostMemoryDevice = false;
	std::unique_ptr<MemoryPools> Pools;
	std::unordered_map<std::uint64_t, MemoryBlock> MemoryBlocks;
	std::uint64_t NextBlock = 1;

	VkSemaphore Timeline = VK_NULL_HANDLE;
	std::uint64_t Submitted = 0;
	VkCommandPool LoosePool = VK_NULL_HANDLE;
	VkCommandBuffer LooseCommands = VK_NULL_HANDLE;
	StagingArena LooseStaging;
	std::deque<std::pair<std::uint64_t, StagingArena>> LooseArenas;
	VkCommandBuffer Upload = VK_NULL_HANDLE;
	VkCommandBuffer Commands = VK_NULL_HANDLE;
	std::array<FrameSlot, FramesInFlight> Slots;
	std::deque<Retired> RetiredObjects;

	VkSwapchainKHR Swapchain = VK_NULL_HANDLE;
	VkColorSpaceKHR SwapchainColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
	std::vector<SwapchainImage> SwapchainImages;
	std::uint32_t AcquiredImage = 0;
	bool Acquired = false;
	bool SwapchainStale = false;

	std::unordered_map<std::uint32_t, BufferEntry> Buffers;
	std::unordered_map<std::uint32_t, bool> Transient;
	std::unordered_map<std::uint32_t, TextureEntry> Textures;
	struct SamplerEntry
	{
		VkSampler state;
		bool linear;
		VkSamplerCreateInfo audit;
	};
	std::unordered_map<std::uint32_t, SamplerEntry> Samplers;
	std::map<SamplerKey, SamplerId> SamplerIds;
	std::unordered_map<std::uint32_t, VertexLayoutDesc> Layouts;
	std::unordered_map<std::uint32_t, PipelineEntry> Pipelines;
	std::unordered_map<std::uint32_t, ComputePipelineEntry> ComputePipelines;
	std::unordered_map<std::uint32_t, ReadbackEntry> Readbacks;

	VkShaderModule PresentVertex = VK_NULL_HANDLE;
	VkShaderModule PresentFragment = VK_NULL_HANDLE;
	VkDescriptorSetLayout PresentSetLayout = VK_NULL_HANDLE;
	VkPipelineLayout PresentLayout = VK_NULL_HANDLE;
	std::map<VkFormat, VkPipeline> PresentPipelines;
	VkSampler PresentLinear = VK_NULL_HANDLE;
	VkSampler PresentNearest = VK_NULL_HANDLE;
	TextureEntry RampTexture;
	std::array<std::uint16_t, PresentRampEntries * 4> LoadedRamp{};
	bool RampLoaded = false;

	PFN_vkCmdBeginDebugUtilsLabelEXT BeginLabel = nullptr;
	PFN_vkCmdEndDebugUtilsLabelEXT EndLabel = nullptr;
	PFN_vkSetDebugUtilsObjectNameEXT SetName = nullptr;

	std::uint32_t NextId = BackbufferTextureValue + 1;
	std::uint64_t OwnedBytes = 0;
	std::uint64_t TransientHeldBytes = 0;
	std::uint64_t TransientPeakBytes = 0;
	std::uint64_t FrameIndex = 0;
	bool InFrame = false;
	std::uint64_t LooseUploadCount = 0;
	bool Rendering = false;
	bool RenderingLabel = false;
	std::uint32_t BackbufferWidth = 0;
	std::uint32_t BackbufferHeight = 0;
	std::uint32_t TargetWidth = 0;
	std::uint32_t TargetHeight = 0;
	PipelineId CurrentPipeline;
	BufferId IndexBuffer;
	std::uint32_t IndexOffset = 0;
	IndexFormat Indices = IndexFormat::UInt16;
	VulkanShaders::ShaderSet Shaders;
	VkDescriptorSetLayout DrawSetLayout = VK_NULL_HANDLE;
	VkPipelineLayout DrawLayout = VK_NULL_HANDLE;
	VkDescriptorSetLayout ComputeSetLayout = VK_NULL_HANDLE;
	VkPipelineLayout ComputeLayout = VK_NULL_HANDLE;
	BufferEntry MissingAttributes;
	BufferEntry EmptyUniforms;
	std::array<TextureEntry, 3> EmptyTextures;
	bool ClipDistances = false;
	bool DrawSetDirty = true;
	std::array<UniformBinding, 2> BoundUniforms{};
	std::array<UniformBinding, 2> BoundInstanceUniforms{};
	std::array<StorageBinding, 2 * StorageSlotCount> BoundStorage{};
	std::array<TextureBinding, MaxVertexTextures> BoundVertexTextures{};
	std::array<TextureBinding, MaxPixelTextures> BoundPixelTextures{};
	std::vector<bool> LabelOnCommands;
	std::uint32_t OpenLabels = 0;
	DrawRecorder *Recorder = nullptr;
	DrawRecording Recording;
	std::unique_ptr<std::FILE, decltype(&std::fclose)> StateAudit{nullptr, &std::fclose};
	bool StateAuditFilterFrames = false;
	std::vector<FrameRange> StateAuditFrames;
	std::uint32_t StateAuditSequence = 0;
	FrameStats Stats;
	FrameStats Finished;
	std::chrono::steady_clock::time_point FrameStart;
	std::chrono::steady_clock::time_point FirstPassStart;
	bool FirstPassSeen = false;
	double GpuMilliseconds = 0.0;
};

bool Has_Extension(const std::vector<VkExtensionProperties> &extensions, const char *name)
{
	return std::any_of(extensions.begin(), extensions.end(),
		[name](const VkExtensionProperties &extension) { return std::strcmp(extension.extensionName, name) == 0; });
}

bool Create_Instance(SDL_Window *window, Context &context, std::string *error)
{
	std::uint32_t available = 0;
	vkEnumerateInstanceExtensionProperties(nullptr, &available, nullptr);
	std::vector<VkExtensionProperties> extensions(available);
	vkEnumerateInstanceExtensionProperties(nullptr, &available, extensions.data());
	std::vector<const char *> enabled;
	if (window != nullptr)
	{
		Uint32 count = 0;
		const char *const *names = SDL_Vulkan_GetInstanceExtensions(&count);
		if (names == nullptr)
		{
			if (error)
				*error = std::string("SDL_Vulkan_GetInstanceExtensions: ") + SDL_GetError();
			return false;
		}
		enabled.assign(names, names + count);
	}
	if (Has_Extension(extensions, VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
	{
		enabled.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
		context.debugUtils = true;
	}
	VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
	application.pApplicationName = "GeneralsX";
	application.pEngineName = "GeneralsX";
	application.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	info.pApplicationInfo = &application;
	info.enabledExtensionCount = std::uint32_t(enabled.size());
	info.ppEnabledExtensionNames = enabled.data();
	const VkResult result = vkCreateInstance(&info, nullptr, &context.instance);
	if (result != VK_SUCCESS)
	{
		if (error)
			*error = Vulkan_Error("vkCreateInstance", result);
		return false;
	}
	if (context.debugUtils)
	{
		auto createMessenger = reinterpret_cast<PFN_vkCreateDebugUtilsMessengerEXT>(
			vkGetInstanceProcAddr(context.instance, "vkCreateDebugUtilsMessengerEXT"));
		if (createMessenger != nullptr)
		{
			VkDebugUtilsMessengerCreateInfoEXT messengerInfo{VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT};
			messengerInfo.messageSeverity =
				VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
			messengerInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
				VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
			messengerInfo.pfnUserCallback = &Validation_Callback;
			createMessenger(context.instance, &messengerInfo, nullptr, &context.debugMessenger);
		}
	}
	if (window != nullptr && !SDL_Vulkan_CreateSurface(window, context.instance, nullptr, &context.surface))
	{
		if (error)
			*error = std::string("SDL_Vulkan_CreateSurface: ") + SDL_GetError();
		return false;
	}
	return true;
}

bool Pick_Device(Context &context, std::string *error)
{
	std::uint32_t count = 0;
	vkEnumeratePhysicalDevices(context.instance, &count, nullptr);
	std::vector<VkPhysicalDevice> devices(count);
	vkEnumeratePhysicalDevices(context.instance, &count, devices.data());
	int best = -1;
	for (VkPhysicalDevice device : devices)
	{
		VkPhysicalDeviceProperties properties{};
		vkGetPhysicalDeviceProperties(device, &properties);
		if (properties.apiVersion < VK_API_VERSION_1_3)
			continue;
		std::uint32_t families = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(device, &families, nullptr);
		std::vector<VkQueueFamilyProperties> familyProperties(families);
		vkGetPhysicalDeviceQueueFamilyProperties(device, &families, familyProperties.data());
		for (std::uint32_t family = 0; family < families; ++family)
		{
			if ((familyProperties[family].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0)
				continue;
			VkBool32 present = VK_TRUE;
			if (context.surface != VK_NULL_HANDLE)
				vkGetPhysicalDeviceSurfaceSupportKHR(device, family, context.surface, &present);
			if (present != VK_TRUE)
				continue;
			const bool compute = (familyProperties[family].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0;
			const int typeScore = properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 3 :
				properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 2 : 1;
			const int score = 2 * typeScore + compute;
			if (score > best)
			{
				best = score;
				context.physical = device;
				context.family = family;
				context.compute = compute;
			}
		}
	}
	if (context.physical == VK_NULL_HANDLE)
	{
		if (error)
			*error = "no Vulkan 1.3 device with a graphics queue";
		return false;
	}
	return true;
}

bool Create_Logical_Device(Context &context, bool windowed, std::string *error)
{
	std::uint32_t available = 0;
	vkEnumerateDeviceExtensionProperties(context.physical, nullptr, &available, nullptr);
	std::vector<VkExtensionProperties> extensions(available);
	vkEnumerateDeviceExtensionProperties(context.physical, nullptr, &available, extensions.data());
	std::vector<const char *> enabled;
	if (windowed)
		enabled.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
	if (Has_Extension(extensions, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME))
	{
		enabled.push_back(VK_EXT_MEMORY_BUDGET_EXTENSION_NAME);
		context.memoryBudget = true;
	}
	VkPhysicalDeviceMaintenance5FeaturesKHR supported5{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_5_FEATURES_KHR};
	VkPhysicalDeviceVulkan13Features supported13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	const bool maintenance5 = Has_Extension(extensions, VK_KHR_MAINTENANCE_5_EXTENSION_NAME);
	if (maintenance5)
		supported13.pNext = &supported5;
	VkPhysicalDeviceVulkan12Features supported12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
	supported12.pNext = &supported13;
	VkPhysicalDeviceFeatures2 supported{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	supported.pNext = &supported12;
	vkGetPhysicalDeviceFeatures2(context.physical, &supported);
	if (supported13.dynamicRendering != VK_TRUE || supported13.synchronization2 != VK_TRUE ||
		supported12.timelineSemaphore != VK_TRUE)
	{
		if (error)
			*error = "the Vulkan device lacks dynamic rendering, synchronization2 or timeline semaphores";
		return false;
	}
	VkPhysicalDeviceMaintenance5FeaturesKHR features5{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MAINTENANCE_5_FEATURES_KHR};
	VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	if (maintenance5 && supported5.maintenance5 == VK_TRUE)
	{
		enabled.push_back(VK_KHR_MAINTENANCE_5_EXTENSION_NAME);
		features5.maintenance5 = VK_TRUE;
		features13.pNext = &features5;
		context.maintenance5 = true;
	}
	features13.dynamicRendering = VK_TRUE;
	features13.synchronization2 = VK_TRUE;
	VkPhysicalDeviceVulkan12Features features12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
	features12.pNext = &features13;
	features12.timelineSemaphore = VK_TRUE;
	features12.samplerMirrorClampToEdge = supported12.samplerMirrorClampToEdge;
	context.mirrorOnce = supported12.samplerMirrorClampToEdge == VK_TRUE;
	VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	features.pNext = &features12;
	features.features.samplerAnisotropy = supported.features.samplerAnisotropy;
	features.features.textureCompressionBC = supported.features.textureCompressionBC;
	features.features.depthBiasClamp = supported.features.depthBiasClamp;
	features.features.depthClamp = supported.features.depthClamp;
	features.features.fillModeNonSolid = supported.features.fillModeNonSolid;
	features.features.shaderClipDistance = supported.features.shaderClipDistance;
	context.features = features.features;
	const float priority = 1.0f;
	VkDeviceQueueCreateInfo queue{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
	queue.queueFamilyIndex = context.family;
	queue.queueCount = 1;
	queue.pQueuePriorities = &priority;
	VkDeviceCreateInfo info{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
	info.pNext = &features;
	info.queueCreateInfoCount = 1;
	info.pQueueCreateInfos = &queue;
	info.enabledExtensionCount = std::uint32_t(enabled.size());
	info.ppEnabledExtensionNames = enabled.data();
	const VkResult result = vkCreateDevice(context.physical, &info, nullptr, &context.device);
	if (result != VK_SUCCESS)
	{
		if (error)
			*error = Vulkan_Error("vkCreateDevice", result);
		return false;
	}
	vkGetDeviceQueue(context.device, context.family, 0, &context.queue);
	return true;
}

void Destroy_Context(Context &context)
{
	if (context.device != VK_NULL_HANDLE)
		vkDestroyDevice(context.device, nullptr);
	if (context.surface != VK_NULL_HANDLE)
		vkDestroySurfaceKHR(context.instance, context.surface, nullptr);
	Destroy_Debug_Messenger(context.instance, context.debugMessenger);
	if (context.instance != VK_NULL_HANDLE)
		vkDestroyInstance(context.instance, nullptr);
	context = {};
}
}

std::uint64_t Vulkan_Validation_Error_Count()
{
	return ValidationErrorCount.load(std::memory_order_relaxed);
}

void Reset_Vulkan_Validation_Error_Count()
{
	ValidationErrorCount.store(0, std::memory_order_relaxed);
}

std::unique_ptr<Device> Create_Vulkan_Device(void *nativeWindow, bool offscreen, std::string *error)
{
	SDL_Window *window = offscreen ? nullptr : static_cast<SDL_Window *>(nativeWindow);
	if (!offscreen && window == nullptr)
	{
		if (error)
			*error = "the Vulkan backend needs an SDL window";
		return nullptr;
	}
	Context context;
	if (!Create_Instance(window, context, error) || !Pick_Device(context, error) ||
		!Create_Logical_Device(context, window != nullptr, error))
	{
		Destroy_Context(context);
		return nullptr;
	}
	auto device = std::make_unique<VulkanDevice>(context, window);
	if (!device->Ready(error))
		return nullptr;
	return device;
}
}
