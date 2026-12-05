#include "GpuRun.h"

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <stdexcept>

namespace ShaderTrial
{
namespace
{

void check(VkResult result, const char *what)
{
	if (result != VK_SUCCESS)
		throw std::runtime_error(std::string(what) + " failed with " + std::to_string(result));
}

VkFormat formatFor(unsigned source)
{
	switch (source)
	{
		case 0: case 1: case 6: case 7: return VK_FORMAT_R32G32B32_SFLOAT;
		case 2: case 3: return VK_FORMAT_R32G32_SFLOAT;
		case 4: return VK_FORMAT_B8G8R8A8_UNORM;
	}
	return VK_FORMAT_UNDEFINED;
}

VkFormat formatFor(const VertexAttribute &attribute)
{
	switch (attribute.format)
	{
		case AttributeFormat::FromSource: return formatFor(attribute.source);
		case AttributeFormat::Float1: return VK_FORMAT_R32_SFLOAT;
		case AttributeFormat::Float2: return VK_FORMAT_R32G32_SFLOAT;
		case AttributeFormat::Float3: return VK_FORMAT_R32G32B32_SFLOAT;
		case AttributeFormat::Float4: return VK_FORMAT_R32G32B32A32_SFLOAT;
		case AttributeFormat::Color: return VK_FORMAT_B8G8R8A8_UNORM;
	}
	return VK_FORMAT_UNDEFINED;
}

uint32_t offsetFor(unsigned source)
{
	switch (source)
	{
		case 0: return offsetof(CapturedVertex, position);
		case 1: return offsetof(CapturedVertex, normal);
		case 2: return offsetof(CapturedVertex, uv);
		case 3: return offsetof(CapturedVertex, uv1);
		case 4: return offsetof(CapturedVertex, color);
		case 6: return offsetof(CapturedVertex, tangent);
		case 7: return offsetof(CapturedVertex, bitangent);
	}
	return 0;
}

VkSamplerAddressMode addressFor(const CapturedSampler &sampler, uint32_t state)
{
	for (const auto &[key, value] : sampler.states)
		if (key == state)
			return value == 3 ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
	return VK_SAMPLER_ADDRESS_MODE_REPEAT;
}

class Context
{
public:
	~Context()
	{
		if (device)
		{
			vkDeviceWaitIdle(device);
			for (auto it = cleanup.rbegin(); it != cleanup.rend(); ++it)
				(*it)();
			vkDestroyDevice(device, nullptr);
		}
		if (instance)
			vkDestroyInstance(instance, nullptr);
	}

	VkInstance instance = VK_NULL_HANDLE;
	VkPhysicalDevice physical = VK_NULL_HANDLE;
	VkDevice device = VK_NULL_HANDLE;
	VkQueue queue = VK_NULL_HANDLE;
	uint32_t family = 0;
	std::vector<std::function<void()>> cleanup;

	uint32_t memoryType(uint32_t bits, VkMemoryPropertyFlags flags) const
	{
		VkPhysicalDeviceMemoryProperties properties;
		vkGetPhysicalDeviceMemoryProperties(physical, &properties);
		for (uint32_t i = 0; i < properties.memoryTypeCount; ++i)
			if ((bits & (1u << i)) && (properties.memoryTypes[i].propertyFlags & flags) == flags)
				return i;
		throw std::runtime_error("no suitable memory type");
	}

	VkDeviceMemory allocate(VkMemoryRequirements requirements, VkMemoryPropertyFlags flags)
	{
		VkMemoryAllocateInfo info{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
		info.allocationSize = requirements.size;
		info.memoryTypeIndex = memoryType(requirements.memoryTypeBits, flags);
		VkDeviceMemory memory;
		check(vkAllocateMemory(device, &info, nullptr, &memory), "vkAllocateMemory");
		cleanup.push_back([this, memory] { vkFreeMemory(device, memory, nullptr); });
		return memory;
	}

	std::pair<VkBuffer, VkDeviceMemory> buffer(VkDeviceSize size, VkBufferUsageFlags usage, const void *data = nullptr)
	{
		VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
		info.size = size;
		info.usage = usage;
		VkBuffer buffer;
		check(vkCreateBuffer(device, &info, nullptr, &buffer), "vkCreateBuffer");
		cleanup.push_back([this, buffer] { vkDestroyBuffer(device, buffer, nullptr); });
		VkMemoryRequirements requirements;
		vkGetBufferMemoryRequirements(device, buffer, &requirements);
		const auto memory = allocate(requirements, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
		check(vkBindBufferMemory(device, buffer, memory, 0), "vkBindBufferMemory");
		if (data)
		{
			void *mapped;
			check(vkMapMemory(device, memory, 0, size, 0, &mapped), "vkMapMemory");
			std::memcpy(mapped, data, size);
			vkUnmapMemory(device, memory);
		}
		return {buffer, memory};
	}

	VkImage image(uint32_t width, uint32_t height, VkFormat format, VkImageUsageFlags usage, uint32_t depth = 0)
	{
		VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
		info.imageType = depth ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
		info.format = format;
		info.extent = {width, height, std::max(depth, 1u)};
		info.mipLevels = 1;
		info.arrayLayers = 1;
		info.samples = VK_SAMPLE_COUNT_1_BIT;
		info.tiling = VK_IMAGE_TILING_OPTIMAL;
		info.usage = usage;
		info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		VkImage image;
		check(vkCreateImage(device, &info, nullptr, &image), "vkCreateImage");
		cleanup.push_back([this, image] { vkDestroyImage(device, image, nullptr); });
		VkMemoryRequirements requirements;
		vkGetImageMemoryRequirements(device, image, &requirements);
		check(vkBindImageMemory(device, image, allocate(requirements, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT), 0), "vkBindImageMemory");
		return image;
	}

	VkImageView view(VkImage image, VkFormat format, VkImageAspectFlags aspect, bool volume = false)
	{
		VkImageViewCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
		info.image = image;
		info.viewType = volume ? VK_IMAGE_VIEW_TYPE_3D : VK_IMAGE_VIEW_TYPE_2D;
		info.format = format;
		info.subresourceRange = {aspect, 0, 1, 0, 1};
		VkImageView view;
		check(vkCreateImageView(device, &info, nullptr, &view), "vkCreateImageView");
		cleanup.push_back([this, view] { vkDestroyImageView(device, view, nullptr); });
		return view;
	}

	VkShaderModule module(const std::vector<uint32_t> &code)
	{
		VkShaderModuleCreateInfo info{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
		info.codeSize = code.size() * sizeof(uint32_t);
		info.pCode = code.data();
		VkShaderModule module;
		check(vkCreateShaderModule(device, &info, nullptr, &module), "vkCreateShaderModule");
		cleanup.push_back([this, module] { vkDestroyShaderModule(device, module, nullptr); });
		return module;
	}
};

void barrier(VkCommandBuffer commands, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags source,
	VkAccessFlags destination, VkPipelineStageFlags sourceStage, VkPipelineStageFlags destinationStage,
	VkImageAspectFlags aspect = VK_IMAGE_ASPECT_COLOR_BIT)
{
	VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
	barrier.oldLayout = from;
	barrier.newLayout = to;
	barrier.srcAccessMask = source;
	barrier.dstAccessMask = destination;
	barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
	barrier.image = image;
	barrier.subresourceRange = {aspect, 0, 1, 0, 1};
	vkCmdPipelineBarrier(commands, sourceStage, destinationStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

Frame render(const Capture &capture, const GpuProgram &program, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height)
{
	setenv("MVK_CONFIG_FAST_MATH_ENABLED", "0", 1);
	Context vk;
	VkApplicationInfo application{VK_STRUCTURE_TYPE_APPLICATION_INFO};
	application.apiVersion = VK_API_VERSION_1_3;
	VkInstanceCreateInfo instanceInfo{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
	instanceInfo.pApplicationInfo = &application;
	check(vkCreateInstance(&instanceInfo, nullptr, &vk.instance), "vkCreateInstance");
	uint32_t count = 1;
	const auto enumerated = vkEnumeratePhysicalDevices(vk.instance, &count, &vk.physical);
	if ((enumerated != VK_SUCCESS && enumerated != VK_INCOMPLETE) || !count)
		throw std::runtime_error("no Vulkan device");
	uint32_t families = 0;
	vkGetPhysicalDeviceQueueFamilyProperties(vk.physical, &families, nullptr);
	std::vector<VkQueueFamilyProperties> familyList(families);
	vkGetPhysicalDeviceQueueFamilyProperties(vk.physical, &families, familyList.data());
	for (uint32_t i = 0; i < families; ++i)
		if (familyList[i].queueFlags & VK_QUEUE_GRAPHICS_BIT)
		{
			vk.family = i;
			break;
		}
	const float priority = 1.0f;
	VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
	queueInfo.queueFamilyIndex = vk.family;
	queueInfo.queueCount = 1;
	queueInfo.pQueuePriorities = &priority;
	const char *extensions[] = {"VK_KHR_portability_subset"};
	VkPhysicalDeviceVulkan13Features features13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
	features13.shaderDemoteToHelperInvocation = VK_TRUE;
	VkPhysicalDeviceFeatures2 features{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2};
	features.pNext = &features13;
	features.features.shaderClipDistance = VK_TRUE;
	VkDeviceCreateInfo deviceInfo{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};
	deviceInfo.pNext = &features;
	deviceInfo.queueCreateInfoCount = 1;
	deviceInfo.pQueueCreateInfos = &queueInfo;
#ifdef __APPLE__
	deviceInfo.enabledExtensionCount = 1;
#endif
	deviceInfo.ppEnabledExtensionNames = extensions;
	check(vkCreateDevice(vk.physical, &deviceInfo, nullptr, &vk.device), "vkCreateDevice");
	vkGetDeviceQueue(vk.device, vk.family, 0, &vk.queue);

	const VkFormat colorFormat = VK_FORMAT_R32G32B32A32_SFLOAT, depthFormat = VK_FORMAT_D32_SFLOAT;
	const VkImage color = vk.image(width, height, colorFormat,
		VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT);
	const VkImage depth = vk.image(width, height, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT);
	const VkImageView colorView = vk.view(color, colorFormat, VK_IMAGE_ASPECT_COLOR_BIT);
	const VkImageView depthView = vk.view(depth, depthFormat, VK_IMAGE_ASPECT_DEPTH_BIT);

	std::vector<VkImage> textures;
	std::vector<VkImageView> textureViews;
	std::vector<VkSampler> samplers;
	std::vector<VkBuffer> staging;
	for (const auto &sampler : capture.samplers)
	{
		const VkImage texture = vk.image(sampler.image.width, sampler.image.height, VK_FORMAT_R8G8B8A8_UNORM,
			VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, sampler.image.volume ? sampler.image.depth : 0);
		textures.push_back(texture);
		textureViews.push_back(vk.view(texture, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_ASPECT_COLOR_BIT, sampler.image.volume));
		staging.push_back(vk.buffer(sampler.image.rgba.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, sampler.image.rgba.data()).first);
		VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
		info.magFilter = VK_FILTER_LINEAR;
		info.minFilter = VK_FILTER_LINEAR;
		info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		info.addressModeU = addressFor(sampler, 1);
		info.addressModeV = addressFor(sampler, 2);
		info.addressModeW = addressFor(sampler, 3);
		info.maxLod = 0.0f;
		VkSampler handle;
		check(vkCreateSampler(vk.device, &info, nullptr, &handle), "vkCreateSampler");
		vk.cleanup.push_back([&vk, handle] { vkDestroySampler(vk.device, handle, nullptr); });
		samplers.push_back(handle);
	}

	const auto vertexBuffer = program.stream ?
		vk.buffer(program.stream->bytes.size(), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, program.stream->bytes.data()).first :
		vk.buffer(capture.vertices.size() * sizeof(CapturedVertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, capture.vertices.data()).first;
	const auto indexBuffer = vk.buffer(capture.indices.size() * sizeof(uint32_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT,
		capture.indices.data()).first;
	std::vector<GpuBuffer> uniforms = program.buffers;
	if (uniforms.empty())
	{
		const auto *vertexBytes = reinterpret_cast<const uint8_t *>(&vsConstants);
		const auto *pixelBytes = reinterpret_cast<const uint8_t *>(&psConstants);
		uniforms.push_back({true, false, program.vertexSpirvBinding, 0, 0, {vertexBytes, vertexBytes + sizeof(vsConstants)}});
		uniforms.push_back({false, true, program.pixelSpirvBinding, 0, 0, {pixelBytes, pixelBytes + sizeof(psConstants)}});
	}
	std::vector<VkBuffer> uniformBuffers;
	for (const auto &uniform : uniforms)
		uniformBuffers.push_back(vk.buffer(uniform.bytes.size(), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, uniform.bytes.data()).first);
	const auto stagesOf = [](const GpuBuffer &uniform) {
		return VkShaderStageFlags((uniform.vertex ? VK_SHADER_STAGE_VERTEX_BIT : 0) | (uniform.pixel ? VK_SHADER_STAGE_FRAGMENT_BIT : 0));
	};
	const VkDeviceSize readbackSize = static_cast<VkDeviceSize>(width) * height * 16;
	const auto readback = vk.buffer(readbackSize, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

	std::vector<VkDescriptorSetLayoutBinding> bindings;
	for (const auto &uniform : uniforms)
		bindings.push_back({uniform.binding, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, stagesOf(uniform), nullptr});
	const auto textureBinding = [&](uint32_t slot) {
		for (const auto &[from, to] : program.textureBindings)
			if (from == slot)
				return to;
		return program.samplerSpirvBase + slot;
	};
	for (const auto &sampler : capture.samplers)
		bindings.push_back({textureBinding(sampler.slot), VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1,
			VK_SHADER_STAGE_FRAGMENT_BIT, nullptr});
	VkDescriptorSetLayoutCreateInfo layoutInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
	layoutInfo.bindingCount = static_cast<uint32_t>(bindings.size());
	layoutInfo.pBindings = bindings.data();
	VkDescriptorSetLayout setLayout;
	check(vkCreateDescriptorSetLayout(vk.device, &layoutInfo, nullptr, &setLayout), "vkCreateDescriptorSetLayout");
	vk.cleanup.push_back([&vk, setLayout] { vkDestroyDescriptorSetLayout(vk.device, setLayout, nullptr); });

	std::vector<VkPushConstantRange> pushRanges;
	const VkShaderStageFlags pushStages = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
	if (!program.push.empty())
		pushRanges.push_back({pushStages, 0, static_cast<uint32_t>(program.push.size())});
	VkPipelineLayoutCreateInfo pipelineLayoutInfo{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
	pipelineLayoutInfo.setLayoutCount = 1;
	pipelineLayoutInfo.pSetLayouts = &setLayout;
	pipelineLayoutInfo.pushConstantRangeCount = static_cast<uint32_t>(pushRanges.size());
	pipelineLayoutInfo.pPushConstantRanges = pushRanges.data();
	VkPipelineLayout pipelineLayout;
	check(vkCreatePipelineLayout(vk.device, &pipelineLayoutInfo, nullptr, &pipelineLayout), "vkCreatePipelineLayout");
	vk.cleanup.push_back([&vk, pipelineLayout] { vkDestroyPipelineLayout(vk.device, pipelineLayout, nullptr); });

	VkDescriptorPoolSize poolSizes[] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 16}, {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 16}};
	VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
	poolInfo.maxSets = 1;
	poolInfo.poolSizeCount = 2;
	poolInfo.pPoolSizes = poolSizes;
	VkDescriptorPool pool;
	check(vkCreateDescriptorPool(vk.device, &poolInfo, nullptr, &pool), "vkCreateDescriptorPool");
	vk.cleanup.push_back([&vk, pool] { vkDestroyDescriptorPool(vk.device, pool, nullptr); });
	VkDescriptorSetAllocateInfo setInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
	setInfo.descriptorPool = pool;
	setInfo.descriptorSetCount = 1;
	setInfo.pSetLayouts = &setLayout;
	VkDescriptorSet set;
	check(vkAllocateDescriptorSets(vk.device, &setInfo, &set), "vkAllocateDescriptorSets");
	std::vector<VkDescriptorBufferInfo> bufferInfos;
	for (size_t i = 0; i < uniforms.size(); ++i)
		bufferInfos.push_back({uniformBuffers[i], 0, uniforms[i].bytes.size()});
	std::vector<VkDescriptorImageInfo> imageInfos;
	for (size_t i = 0; i < samplers.size(); ++i)
		imageInfos.push_back({samplers[i], textureViews[i], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL});
	std::vector<VkWriteDescriptorSet> writes;
	for (size_t i = 0; i < uniforms.size(); ++i)
	{
		VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		write.dstSet = set;
		write.dstBinding = uniforms[i].binding;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		write.pBufferInfo = &bufferInfos[i];
		writes.push_back(write);
	}
	for (size_t i = 0; i < imageInfos.size(); ++i)
	{
		VkWriteDescriptorSet write{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
		write.dstSet = set;
		write.dstBinding = textureBinding(capture.samplers[i].slot);
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		write.pImageInfo = &imageInfos[i];
		writes.push_back(write);
	}
	vkUpdateDescriptorSets(vk.device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);

	VkAttachmentDescription attachments[2]{};
	attachments[0].format = colorFormat;
	attachments[0].samples = VK_SAMPLE_COUNT_1_BIT;
	attachments[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
	attachments[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
	attachments[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
	attachments[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachments[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	attachments[0].finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
	attachments[1] = attachments[0];
	attachments[1].format = depthFormat;
	attachments[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
	attachments[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
	VkAttachmentReference colorReference{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
	VkAttachmentReference depthReference{1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL};
	VkSubpassDescription subpass{};
	subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
	subpass.colorAttachmentCount = 1;
	subpass.pColorAttachments = &colorReference;
	subpass.pDepthStencilAttachment = &depthReference;
	VkRenderPassCreateInfo renderPassInfo{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO};
	renderPassInfo.attachmentCount = 2;
	renderPassInfo.pAttachments = attachments;
	renderPassInfo.subpassCount = 1;
	renderPassInfo.pSubpasses = &subpass;
	VkRenderPass renderPass;
	check(vkCreateRenderPass(vk.device, &renderPassInfo, nullptr, &renderPass), "vkCreateRenderPass");
	vk.cleanup.push_back([&vk, renderPass] { vkDestroyRenderPass(vk.device, renderPass, nullptr); });
	const VkImageView views[] = {colorView, depthView};
	VkFramebufferCreateInfo framebufferInfo{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO};
	framebufferInfo.renderPass = renderPass;
	framebufferInfo.attachmentCount = 2;
	framebufferInfo.pAttachments = views;
	framebufferInfo.width = width;
	framebufferInfo.height = height;
	framebufferInfo.layers = 1;
	VkFramebuffer framebuffer;
	check(vkCreateFramebuffer(vk.device, &framebufferInfo, nullptr, &framebuffer), "vkCreateFramebuffer");
	vk.cleanup.push_back([&vk, framebuffer] { vkDestroyFramebuffer(vk.device, framebuffer, nullptr); });

	VkPipelineShaderStageCreateInfo stages[2]{};
	stages[0].sType = stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
	stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
	stages[0].module = vk.module(program.vertexSpirv);
	stages[0].pName = program.vertexEntry.c_str();
	stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
	stages[1].module = vk.module(program.pixelSpirv);
	stages[1].pName = program.pixelEntry.c_str();
	VkVertexInputBindingDescription vertexBinding{0, program.stream ? program.stream->stride : uint32_t(sizeof(CapturedVertex)),
		VK_VERTEX_INPUT_RATE_VERTEX};
	std::vector<VkVertexInputAttributeDescription> attributes;
	for (const auto &attribute : program.attributes)
		attributes.push_back({attribute.location, 0, formatFor(attribute),
			attribute.format == AttributeFormat::FromSource ? offsetFor(attribute.source) : attribute.offset});
	VkPipelineVertexInputStateCreateInfo vertexInput{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
	vertexInput.vertexBindingDescriptionCount = 1;
	vertexInput.pVertexBindingDescriptions = &vertexBinding;
	vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
	vertexInput.pVertexAttributeDescriptions = attributes.data();
	VkPipelineInputAssemblyStateCreateInfo assembly{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
	assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
	VkViewport viewport{0.0f, float(height), float(width), -float(height), 0.0f, 1.0f};
	if (program.crop)
	{
		const auto &[scaleX, scaleY, offsetX, offsetY] = *program.crop;
		viewport.width = scaleX * float(width);
		viewport.x = (offsetX + 1.0f - scaleX) * 0.5f * float(width);
		viewport.height = -scaleY * float(height);
		viewport.y = (1.0f - offsetY) * 0.5f * float(height) + scaleY * 0.5f * float(height);
	}
	VkRect2D scissor{{0, 0}, {width, height}};
	VkPipelineViewportStateCreateInfo viewportState{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
	viewportState.viewportCount = 1;
	viewportState.pViewports = &viewport;
	viewportState.scissorCount = 1;
	viewportState.pScissors = &scissor;
	VkPipelineRasterizationStateCreateInfo raster{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
	raster.polygonMode = VK_POLYGON_MODE_FILL;
	raster.cullMode = VK_CULL_MODE_NONE;
	raster.lineWidth = 1.0f;
	VkPipelineMultisampleStateCreateInfo multisample{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
	multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
	VkPipelineDepthStencilStateCreateInfo depthState{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
	depthState.depthTestEnable = VK_TRUE;
	depthState.depthWriteEnable = VK_TRUE;
	depthState.depthCompareOp = VK_COMPARE_OP_LESS;
	VkPipelineColorBlendAttachmentState blendAttachment{};
	blendAttachment.colorWriteMask = 0xf;
	VkPipelineColorBlendStateCreateInfo blend{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
	blend.attachmentCount = 1;
	blend.pAttachments = &blendAttachment;
	VkGraphicsPipelineCreateInfo pipelineInfo{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
	pipelineInfo.stageCount = 2;
	pipelineInfo.pStages = stages;
	pipelineInfo.pVertexInputState = &vertexInput;
	pipelineInfo.pInputAssemblyState = &assembly;
	pipelineInfo.pViewportState = &viewportState;
	pipelineInfo.pRasterizationState = &raster;
	pipelineInfo.pMultisampleState = &multisample;
	pipelineInfo.pDepthStencilState = &depthState;
	pipelineInfo.pColorBlendState = &blend;
	pipelineInfo.layout = pipelineLayout;
	pipelineInfo.renderPass = renderPass;
	VkPipeline pipeline;
	check(vkCreateGraphicsPipelines(vk.device, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &pipeline), "vkCreateGraphicsPipelines");
	vk.cleanup.push_back([&vk, pipeline] { vkDestroyPipeline(vk.device, pipeline, nullptr); });

	VkCommandPoolCreateInfo commandPoolInfo{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
	commandPoolInfo.queueFamilyIndex = vk.family;
	VkCommandPool commandPool;
	check(vkCreateCommandPool(vk.device, &commandPoolInfo, nullptr, &commandPool), "vkCreateCommandPool");
	vk.cleanup.push_back([&vk, commandPool] { vkDestroyCommandPool(vk.device, commandPool, nullptr); });
	VkCommandBufferAllocateInfo commandInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
	commandInfo.commandPool = commandPool;
	commandInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
	commandInfo.commandBufferCount = 1;
	VkCommandBuffer commands;
	check(vkAllocateCommandBuffers(vk.device, &commandInfo, &commands), "vkAllocateCommandBuffers");
	VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
	check(vkBeginCommandBuffer(commands, &begin), "vkBeginCommandBuffer");
	for (size_t i = 0; i < textures.size(); ++i)
	{
		barrier(commands, textures[i], VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
			VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
		VkBufferImageCopy region{};
		region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
		region.imageExtent = {capture.samplers[i].image.width, capture.samplers[i].image.height, capture.samplers[i].image.depth};
		vkCmdCopyBufferToImage(commands, staging[i], textures[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
		barrier(commands, textures[i], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
			VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
			VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
	}
	VkClearValue clears[2];
	clears[0].color = {{0.0f, 0.0f, 0.0f, 0.0f}};
	clears[1].depthStencil = {1.0f, 0};
	VkRenderPassBeginInfo passBegin{VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO};
	passBegin.renderPass = renderPass;
	passBegin.framebuffer = framebuffer;
	passBegin.renderArea = scissor;
	passBegin.clearValueCount = 2;
	passBegin.pClearValues = clears;
	vkCmdBeginRenderPass(commands, &passBegin, VK_SUBPASS_CONTENTS_INLINE);
	vkCmdBindPipeline(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
	vkCmdBindDescriptorSets(commands, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout, 0, 1, &set, 0, nullptr);
	if (!program.push.empty())
		vkCmdPushConstants(commands, pipelineLayout, pushStages, 0, static_cast<uint32_t>(program.push.size()),
			program.push.data());
	const VkDeviceSize zero = 0;
	vkCmdBindVertexBuffers(commands, 0, 1, &vertexBuffer, &zero);
	vkCmdBindIndexBuffer(commands, indexBuffer, 0, VK_INDEX_TYPE_UINT32);
	vkCmdDrawIndexed(commands, static_cast<uint32_t>(capture.indices.size()), 1, 0, 0, 0);
	vkCmdEndRenderPass(commands);
	VkBufferImageCopy copy{};
	copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
	copy.imageExtent = {width, height, 1};
	vkCmdCopyImageToBuffer(commands, color, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.first, 1, &copy);
	check(vkEndCommandBuffer(commands), "vkEndCommandBuffer");
	VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
	submit.commandBufferCount = 1;
	submit.pCommandBuffers = &commands;
	check(vkQueueSubmit(vk.queue, 1, &submit, VK_NULL_HANDLE), "vkQueueSubmit");
	check(vkQueueWaitIdle(vk.queue), "vkQueueWaitIdle");

	Frame frame;
	frame.width = width;
	frame.height = height;
	frame.rgba.resize(static_cast<size_t>(width) * height * 4);
	void *mapped;
	check(vkMapMemory(vk.device, readback.second, 0, readbackSize, 0, &mapped), "vkMapMemory");
	std::memcpy(frame.rgba.data(), mapped, readbackSize);
	vkUnmapMemory(vk.device, readback.second);
	return frame;
}

}

std::optional<Frame> renderVulkan(const Capture &capture, const GpuProgram &program, const ConstantBlock &vsConstants,
	const ConstantBlock &psConstants, uint32_t width, uint32_t height, std::string &error)
{
	try
	{
		return render(capture, program, vsConstants, psConstants, width, height);
	}
	catch (const std::exception &failure)
	{
		error = failure.what();
		return std::nullopt;
	}
}

}
