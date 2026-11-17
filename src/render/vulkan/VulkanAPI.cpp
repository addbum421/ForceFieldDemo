#include "VulkanAPI.hpp"

// vulkan 헤더(VulkanAPI.hpp) 다음에 GLFW 를 include 해야 glfwCreateWindowSurface 가 선언된다.
#include "vulkan_requirement.hpp"

#include <vulkan/vulkan_format_traits.hpp>   // vk::blockSize

#include <algorithm>
#include <array>
#include <cstring>
#include <format>
#include <iostream>
#include <stdexcept>

namespace ffd::gfx
{

namespace
{
constexpr uint32_t kDefaultMaxBindlessImages   = 1024;
constexpr uint32_t kDefaultMaxBindlessSamplers = 64;
constexpr uint64_t kNoTimeout = std::numeric_limits<uint64_t>::max();

bool hasExtension(const std::vector<vk::ExtensionProperties>& props, const char* name)
{
    return std::ranges::any_of(props, [&](const vk::ExtensionProperties& p) { return std::strcmp(p.extensionName, name) == 0; });
}

std::vector<uint32_t> makeSlotPool(uint32_t count)
{
    // 낮은 인덱스부터 쓰도록 역순으로 채움 (pop_back)
    std::vector<uint32_t> pool(count);
    for (uint32_t i = 0; i < count; ++i) pool[i] = count - 1 - i;
    return pool;
}
} // namespace

// ===========================================================================
// Construction / destruction
// ===========================================================================
VulkanAPI::VulkanAPI(GLFWwindow* window, std::string_view appName)
{
    initInstance(appName);
    initSurface(window);
    pickPhysicalDevice();
    initDevice();
    initBindless();
    initImmediate();
}

VulkanAPI::~VulkanAPI()
{
    if (*device_)
    {
        device_.waitIdle();
        collectGarbage(true);
    }
}

void VulkanAPI::initInstance(std::string_view appName)
{
    const std::string name(appName);
    const vk::ApplicationInfo appInfo{
        .pApplicationName   = name.c_str(),
        .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
        .pEngineName        = "ForceFieldDemo",
        .engineVersion      = VK_MAKE_VERSION(1, 0, 0),
        .apiVersion         = kApiVersion,
    };

    const auto available = context_.enumerateInstanceExtensionProperties();
    auto extensions = getRequiredInstanceExtensions();
    for (const char* ext : extensions)
        if (!hasExtension(available, ext))
            throw std::runtime_error(std::format("Required instance extension not available: {}", ext));
    debugUtils_ = enableValidationLayers;

    vk::InstanceCreateFlags flags{};
    if (hasExtension(available, vk::KHRPortabilityEnumerationExtensionName))   // MoltenVK 등 portability 드라이버 열거
    {
        extensions.push_back(vk::KHRPortabilityEnumerationExtensionName);
        flags |= vk::InstanceCreateFlagBits::eEnumeratePortabilityKHR;
    }

    std::vector<const char*> layers;
    if constexpr (enableValidationLayers)
    {
        const auto layerProps = context_.enumerateInstanceLayerProperties();
        const bool hasValidation = std::ranges::any_of(layerProps, [](const vk::LayerProperties& p) {
            return std::strcmp(p.layerName, kValidationLayerName) == 0;
        });
        if (hasValidation) layers.push_back(kValidationLayerName);
        else std::cerr << "[vk] validation layer not found, continuing without it\n";
    }

    instance_ = vk::raii::Instance(context_, vk::InstanceCreateInfo{
        .flags                   = flags,
        .pApplicationInfo        = &appInfo,
        .enabledLayerCount       = static_cast<uint32_t>(layers.size()),
        .ppEnabledLayerNames     = layers.data(),
        .enabledExtensionCount   = static_cast<uint32_t>(extensions.size()),
        .ppEnabledExtensionNames = extensions.data(),
    });

    if (debugUtils_)
    {
        debugMessenger_ = instance_.createDebugUtilsMessengerEXT(vk::DebugUtilsMessengerCreateInfoEXT{
            .messageSeverity = vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning
                             | vk::DebugUtilsMessageSeverityFlagBitsEXT::eError,
            .messageType     = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral
                             | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation
                             | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
            .pfnUserCallback = &debugCallback,
        });
    }
}

void VulkanAPI::initSurface(GLFWwindow* window)
{
    if (!window) throw std::invalid_argument("VulkanAPI: window is null");
    VkSurfaceKHR raw = VK_NULL_HANDLE;
    if (glfwCreateWindowSurface(static_cast<VkInstance>(*instance_), window, nullptr, &raw) != VK_SUCCESS)
        throw std::runtime_error("Failed to create window surface");
    surface_ = vk::raii::SurfaceKHR(instance_, raw);
}

void VulkanAPI::pickPhysicalDevice()
{
    auto devices = instance_.enumeratePhysicalDevices();
    if (devices.empty()) throw std::runtime_error("No Vulkan physical device found");

    std::string rejected;
    int bestScore = -1;
    for (auto& pd : devices)
    {
        const auto props = pd.getProperties();
        auto reject = [&](std::string_view why) { rejected += std::format("\n  - {}: {}", props.deviceName.data(), why); };

        if (props.apiVersion < vk::ApiVersion13) { reject("Vulkan 1.3 not supported"); continue; }
        if (!hasExtension(pd.enumerateDeviceExtensionProperties(), vk::KHRSwapchainExtensionName)) { reject("no VK_KHR_swapchain"); continue; }

        const auto chain = pd.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan12Features,
                                           vk::PhysicalDeviceVulkan13Features>();
        const auto& f12 = chain.get<vk::PhysicalDeviceVulkan12Features>();
        const auto& f13 = chain.get<vk::PhysicalDeviceVulkan13Features>();
        if (!f13.dynamicRendering || !f13.synchronization2) { reject("dynamicRendering/synchronization2 missing"); continue; }
        if (!f12.bufferDeviceAddress)                       { reject("bufferDeviceAddress missing"); continue; }
        if (!f12.descriptorIndexing || !f12.runtimeDescriptorArray || !f12.descriptorBindingPartiallyBound
            || !f12.descriptorBindingSampledImageUpdateAfterBind || !f12.descriptorBindingStorageImageUpdateAfterBind
            || !f12.descriptorBindingUpdateUnusedWhilePending)
        { reject("descriptor indexing (bindless) features missing"); continue; }

        const auto families = pd.getQueueFamilyProperties();
        std::optional<uint32_t> family;
        for (uint32_t i = 0; i < families.size(); ++i)
        {
            const auto f = families[i].queueFlags;
            if ((f & vk::QueueFlagBits::eGraphics) && (f & vk::QueueFlagBits::eCompute) && pd.getSurfaceSupportKHR(i, *surface_))
            { family = i; break; }
        }
        if (!family) { reject("no graphics+compute+present queue"); continue; }

        int score = 1;
        if (props.deviceType == vk::PhysicalDeviceType::eDiscreteGpu)   score += 1000;
        if (props.deviceType == vk::PhysicalDeviceType::eIntegratedGpu) score += 100;
        if (score > bestScore)
        {
            bestScore       = score;
            physicalDevice_ = std::move(pd);
            queueFamily_    = *family;
        }
    }
    if (bestScore < 0) throw std::runtime_error("No suitable GPU found:" + rejected);

    properties_       = physicalDevice_.getProperties();
    memoryProperties_ = physicalDevice_.getMemoryProperties();

    const auto props2 = physicalDevice_.getProperties2<vk::PhysicalDeviceProperties2, vk::PhysicalDeviceVulkan12Properties>();
    const auto& p12 = props2.get<vk::PhysicalDeviceVulkan12Properties>();
    driverName_ = p12.driverName.data();

    // bindless 배열 크기는 디바이스 한계로 clamp
    maxBindlessImages_ = std::min({ kDefaultMaxBindlessImages,
                                    p12.maxDescriptorSetUpdateAfterBindSampledImages,
                                    p12.maxDescriptorSetUpdateAfterBindStorageImages,
                                    p12.maxPerStageDescriptorUpdateAfterBindSampledImages,
                                    p12.maxPerStageDescriptorUpdateAfterBindStorageImages });
    maxBindlessSamplers_ = std::min({ kDefaultMaxBindlessSamplers,
                                      p12.maxDescriptorSetUpdateAfterBindSamplers,
                                      p12.maxPerStageDescriptorUpdateAfterBindSamplers,
                                      properties_.limits.maxSamplerAllocationCount });

    std::cout << std::format("[vk] GPU: {} ({}), Vulkan {}.{}.{}\n", properties_.deviceName.data(), driverName_,
                             VK_API_VERSION_MAJOR(properties_.apiVersion),
                             VK_API_VERSION_MINOR(properties_.apiVersion),
                             VK_API_VERSION_PATCH(properties_.apiVersion));
}

void VulkanAPI::initDevice()
{
    const auto exts = physicalDevice_.enumerateDeviceExtensionProperties();
    std::vector<const char*> deviceExtensions{ vk::KHRSwapchainExtensionName };
    // portability 드라이버(MoltenVK)는 이 확장이 존재하면 반드시 활성화해야 한다.
    if (hasExtension(exts, "VK_KHR_portability_subset")) deviceExtensions.push_back("VK_KHR_portability_subset");

    const auto supported = physicalDevice_.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan11Features,
                                                        vk::PhysicalDeviceVulkan12Features>();
    const auto& sf  = supported.get<vk::PhysicalDeviceFeatures2>().features;
    const auto& s11 = supported.get<vk::PhysicalDeviceVulkan11Features>();
    const auto& s12 = supported.get<vk::PhysicalDeviceVulkan12Features>();

    vk::StructureChain<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan11Features,
                       vk::PhysicalDeviceVulkan12Features, vk::PhysicalDeviceVulkan13Features> chain{
        vk::PhysicalDeviceFeatures2{ .features = {
            .fillModeNonSolid  = sf.fillModeNonSolid,
            .samplerAnisotropy = sf.samplerAnisotropy,
            .shaderInt64       = sf.shaderInt64,
        } },
        vk::PhysicalDeviceVulkan11Features{ .shaderDrawParameters = s11.shaderDrawParameters },
        vk::PhysicalDeviceVulkan12Features{
            .descriptorIndexing                           = vk::True,
            .shaderSampledImageArrayNonUniformIndexing    = s12.shaderSampledImageArrayNonUniformIndexing,
            .shaderStorageImageArrayNonUniformIndexing    = s12.shaderStorageImageArrayNonUniformIndexing,
            .descriptorBindingSampledImageUpdateAfterBind = vk::True,
            .descriptorBindingStorageImageUpdateAfterBind = vk::True,
            .descriptorBindingUpdateUnusedWhilePending    = vk::True,
            .descriptorBindingPartiallyBound              = vk::True,
            .runtimeDescriptorArray                       = vk::True,
            .scalarBlockLayout                            = s12.scalarBlockLayout,
            .timelineSemaphore                            = s12.timelineSemaphore,
            .bufferDeviceAddress                          = vk::True,
        },
        vk::PhysicalDeviceVulkan13Features{
            .synchronization2 = vk::True,
            .dynamicRendering = vk::True,
            .maintenance4     = vk::True,
        },
    };

    const float priority = 1.0f;
    const vk::DeviceQueueCreateInfo qci{ .queueFamilyIndex = queueFamily_, .queueCount = 1, .pQueuePriorities = &priority };
    device_ = vk::raii::Device(physicalDevice_, vk::DeviceCreateInfo{
        .pNext                   = &chain.get<vk::PhysicalDeviceFeatures2>(),
        .queueCreateInfoCount    = 1,
        .pQueueCreateInfos       = &qci,
        .enabledExtensionCount   = static_cast<uint32_t>(deviceExtensions.size()),
        .ppEnabledExtensionNames = deviceExtensions.data(),
    });
    queue_ = vk::raii::Queue(device_, queueFamily_, 0);
}

void VulkanAPI::initBindless()
{
    const std::array bindings{
        vk::DescriptorSetLayoutBinding{ .binding = kBindingSampledImages, .descriptorType = vk::DescriptorType::eSampledImage,
                                        .descriptorCount = maxBindlessImages_, .stageFlags = vk::ShaderStageFlagBits::eAll },
        vk::DescriptorSetLayoutBinding{ .binding = kBindingStorageImages, .descriptorType = vk::DescriptorType::eStorageImage,
                                        .descriptorCount = maxBindlessImages_, .stageFlags = vk::ShaderStageFlagBits::eAll },
        vk::DescriptorSetLayoutBinding{ .binding = kBindingSamplers, .descriptorType = vk::DescriptorType::eSampler,
                                        .descriptorCount = maxBindlessSamplers_, .stageFlags = vk::ShaderStageFlagBits::eAll },
    };
    constexpr vk::DescriptorBindingFlags bindingFlag = vk::DescriptorBindingFlagBits::ePartiallyBound
                                                     | vk::DescriptorBindingFlagBits::eUpdateAfterBind
                                                     | vk::DescriptorBindingFlagBits::eUpdateUnusedWhilePending;
    const std::array<vk::DescriptorBindingFlags, bindings.size()> flags{ bindingFlag, bindingFlag, bindingFlag };

    const vk::DescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{
        .bindingCount = static_cast<uint32_t>(flags.size()), .pBindingFlags = flags.data() };
    bindlessLayout_ = vk::raii::DescriptorSetLayout(device_, vk::DescriptorSetLayoutCreateInfo{
        .pNext        = &flagsInfo,
        .flags        = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool,
        .bindingCount = static_cast<uint32_t>(bindings.size()),
        .pBindings    = bindings.data(),
    });

    const std::array poolSizes{
        vk::DescriptorPoolSize{ vk::DescriptorType::eSampledImage, maxBindlessImages_ },
        vk::DescriptorPoolSize{ vk::DescriptorType::eStorageImage, maxBindlessImages_ },
        vk::DescriptorPoolSize{ vk::DescriptorType::eSampler,      maxBindlessSamplers_ },
    };
    bindlessPool_ = vk::raii::DescriptorPool(device_, vk::DescriptorPoolCreateInfo{
        .flags         = vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind | vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet,
        .maxSets       = 1,
        .poolSizeCount = static_cast<uint32_t>(poolSizes.size()),
        .pPoolSizes    = poolSizes.data(),
    });

    const vk::DescriptorSetAllocateInfo ai{ .descriptorPool = *bindlessPool_, .descriptorSetCount = 1, .pSetLayouts = &*bindlessLayout_ };
    bindlessSet_ = std::move(vk::raii::DescriptorSets(device_, ai).front());

    const vk::PushConstantRange pcRange{ .stageFlags = vk::ShaderStageFlagBits::eAll, .offset = 0, .size = kMaxPushConstantSize };
    pipelineLayout_ = vk::raii::PipelineLayout(device_, vk::PipelineLayoutCreateInfo{
        .setLayoutCount = 1, .pSetLayouts = &*bindlessLayout_,
        .pushConstantRangeCount = 1, .pPushConstantRanges = &pcRange,
    });

    freeTextureSlots_ = makeSlotPool(maxBindlessImages_);
    freeStorageSlots_ = makeSlotPool(maxBindlessImages_);
    freeSamplerSlots_ = makeSlotPool(maxBindlessSamplers_);
}

void VulkanAPI::initImmediate()
{
    immPool_ = vk::raii::CommandPool(device_, vk::CommandPoolCreateInfo{
        .flags = vk::CommandPoolCreateFlagBits::eResetCommandBuffer, .queueFamilyIndex = queueFamily_ });
    immCmd_ = std::move(vk::raii::CommandBuffers(device_, vk::CommandBufferAllocateInfo{
        .commandPool = *immPool_, .level = vk::CommandBufferLevel::ePrimary, .commandBufferCount = 1 }).front());
    immFence_ = vk::raii::Fence(device_, vk::FenceCreateInfo{});
}

void VulkanAPI::initFrames(uint32_t count)
{
    frames_.clear();
    frames_.resize(count);
    for (auto& f : frames_)
    {
        f.pool = vk::raii::CommandPool(device_, vk::CommandPoolCreateInfo{
            .flags = vk::CommandPoolCreateFlagBits::eTransient, .queueFamilyIndex = queueFamily_ });
        f.cmd = std::move(vk::raii::CommandBuffers(device_, vk::CommandBufferAllocateInfo{
            .commandPool = *f.pool, .level = vk::CommandBufferLevel::ePrimary, .commandBufferCount = 1 }).front());
        f.imageAcquired = vk::raii::Semaphore(device_, vk::SemaphoreCreateInfo{});
        f.inFlight      = vk::raii::Fence(device_, vk::FenceCreateInfo{ .flags = vk::FenceCreateFlagBits::eSignaled });
    }
}

// ===========================================================================
// Swapchain
// ===========================================================================
void VulkanAPI::createSwapchain(vk::Extent2D extent, vk::PresentModeKHR presentMode, uint32_t framesInFlight)
{
    if (framesInFlight == 0) throw std::invalid_argument("framesInFlight must be >= 1");
    waitIdle();
    presentMode_ = presentMode;
    initFrames(framesInFlight);
    buildSwapchain(extent);
}

void VulkanAPI::recreateSwapchain(vk::Extent2D extent)
{
    if (frames_.empty()) throw std::logic_error("recreateSwapchain() called before createSwapchain()");
    if (frameActive_)    throw std::logic_error("recreateSwapchain() called inside a frame");
    if (extent.width == 0 || extent.height == 0) return;   // 최소화 상태: 복원될 때 다시 호출
    waitIdle();
    buildSwapchain(extent);
}

void VulkanAPI::buildSwapchain(vk::Extent2D desired)
{
    const auto caps = physicalDevice_.getSurfaceCapabilitiesKHR(*surface_);

    const auto formats = physicalDevice_.getSurfaceFormatsKHR(*surface_);
    vk::SurfaceFormatKHR chosen = formats.front();
    for (const auto& f : formats)
        if ((f.format == vk::Format::eB8G8R8A8Srgb || f.format == vk::Format::eR8G8B8A8Srgb)
            && f.colorSpace == vk::ColorSpaceKHR::eSrgbNonlinear)
        { chosen = f; break; }

    const auto modes = physicalDevice_.getSurfacePresentModesKHR(*surface_);
    const vk::PresentModeKHR mode = std::ranges::find(modes, presentMode_) != modes.end() ? presentMode_ : vk::PresentModeKHR::eFifo;

    vk::Extent2D extent = caps.currentExtent;
    if (extent.width == std::numeric_limits<uint32_t>::max())
    {
        extent.width  = std::clamp(desired.width,  caps.minImageExtent.width,  caps.maxImageExtent.width);
        extent.height = std::clamp(desired.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (extent.width == 0 || extent.height == 0) { swapchainDirty_ = true; return; }   // 최소화

    uint32_t imageCount = std::max(caps.minImageCount + 1, static_cast<uint32_t>(frames_.size()));
    if (caps.maxImageCount > 0) imageCount = std::min(imageCount, caps.maxImageCount);

    vk::raii::SwapchainKHR newSwapchain(device_, vk::SwapchainCreateInfoKHR{
        .surface          = *surface_,
        .minImageCount    = imageCount,
        .imageFormat      = chosen.format,
        .imageColorSpace  = chosen.colorSpace,
        .imageExtent      = extent,
        .imageArrayLayers = 1,
        .imageUsage       = vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferDst,
        .imageSharingMode = vk::SharingMode::eExclusive,
        .preTransform     = caps.currentTransform,
        .compositeAlpha   = vk::CompositeAlphaFlagBitsKHR::eOpaque,
        .presentMode      = mode,
        .clipped          = vk::True,
        .oldSwapchain     = *swapchain_,
    });

    // 호출 전 waitIdle 이 보장되므로 이전 뷰/세마포어/스왑체인을 즉시 파괴해도 안전
    swapchainViews_.clear();
    renderFinished_.clear();
    swapchain_ = std::move(newSwapchain);

    swapchainFormat_ = chosen.format;
    swapchainExtent_ = extent;
    swapchainMinImageCount_ = imageCount;
    presentMode_ = mode;
    swapchainImages_ = swapchain_.getImages();
    for (vk::Image img : swapchainImages_)
    {
        swapchainViews_.emplace_back(device_, vk::ImageViewCreateInfo{
            .image = img, .viewType = vk::ImageViewType::e2D, .format = chosen.format,
            .subresourceRange = { vk::ImageAspectFlagBits::eColor, 0, 1, 0, 1 } });
        renderFinished_.emplace_back(device_, vk::SemaphoreCreateInfo{});
    }
    swapchainDirty_ = false;
}

// ===========================================================================
// Frame
// ===========================================================================
std::optional<VulkanAPI::Frame> VulkanAPI::beginFrame()
{
    if (frames_.empty()) throw std::logic_error("beginFrame() called before createSwapchain()");
    if (frameActive_)    throw std::logic_error("beginFrame() called twice without endFrame()");
    if (swapchainDirty_ || !*swapchain_) return std::nullopt;

    const uint32_t frameIndex = static_cast<uint32_t>(frameNumber_ % frames_.size());
    FrameData& frame = frames_[frameIndex];

    (void)device_.waitForFences(*frame.inFlight, vk::True, kNoTimeout);
    collectGarbage(false);

    try
    {
        const auto [result, imageIndex] = swapchain_.acquireNextImage(kNoTimeout, *frame.imageAcquired, nullptr);
        if (result == vk::Result::eSuboptimalKHR) swapchainDirty_ = true;   // 이번 프레임은 그리고, 다음에 재생성
        imageIndex_ = imageIndex;
    }
    catch (const vk::OutOfDateKHRError&)
    {
        swapchainDirty_ = true;
        return std::nullopt;
    }

    // acquire 성공 후에만 fence 를 리셋해야 out-of-date 시 데드락이 없다.
    device_.resetFences(*frame.inFlight);
    frame.pool.reset();
    frame.cmd.begin(vk::CommandBufferBeginInfo{ .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit });

    // 전역 bindless set 은 프레임 시작 시 한 번 바인딩 (모든 파이프라인이 같은 layout)
    frame.cmd.bindDescriptorSets(vk::PipelineBindPoint::eGraphics, *pipelineLayout_, kBindlessSet, *bindlessSet_, nullptr);
    frame.cmd.bindDescriptorSets(vk::PipelineBindPoint::eCompute,  *pipelineLayout_, kBindlessSet, *bindlessSet_, nullptr);

    frameActive_ = true;
    return Frame{
        .cmd        = *frame.cmd,
        .number     = frameNumber_,
        .index      = frameIndex,
        .imageIndex = imageIndex_,
        .image      = swapchainImages_[imageIndex_],
        .view       = *swapchainViews_[imageIndex_],
        .extent     = swapchainExtent_,
        .format     = swapchainFormat_,
    };
}

void VulkanAPI::endFrame()
{
    if (!frameActive_) throw std::logic_error("endFrame() called without beginFrame()");
    FrameData& frame = frames_[frameNumber_ % frames_.size()];
    frame.cmd.end();

    const vk::SemaphoreSubmitInfo waitInfo{
        .semaphore = *frame.imageAcquired,
        .stageMask = vk::PipelineStageFlagBits2::eColorAttachmentOutput | vk::PipelineStageFlagBits2::eAllTransfer };
    const vk::SemaphoreSubmitInfo signalInfo{
        .semaphore = *renderFinished_[imageIndex_], .stageMask = vk::PipelineStageFlagBits2::eAllCommands };
    const vk::CommandBufferSubmitInfo cmdInfo{ .commandBuffer = *frame.cmd };
    queue_.submit2(vk::SubmitInfo2{
        .waitSemaphoreInfoCount   = 1, .pWaitSemaphoreInfos   = &waitInfo,
        .commandBufferInfoCount   = 1, .pCommandBufferInfos   = &cmdInfo,
        .signalSemaphoreInfoCount = 1, .pSignalSemaphoreInfos = &signalInfo }, *frame.inFlight);

    const vk::SwapchainKHR swapchain      = *swapchain_;
    const vk::Semaphore    renderFinished = *renderFinished_[imageIndex_];
    try
    {
        const vk::Result r = queue_.presentKHR(vk::PresentInfoKHR{
            .waitSemaphoreCount = 1, .pWaitSemaphores = &renderFinished,
            .swapchainCount = 1, .pSwapchains = &swapchain, .pImageIndices = &imageIndex_ });
        if (r == vk::Result::eSuboptimalKHR) swapchainDirty_ = true;
    }
    catch (const vk::OutOfDateKHRError&)
    {
        swapchainDirty_ = true;
    }

    frameActive_ = false;
    ++frameNumber_;
}

void VulkanAPI::waitIdle()
{
    if (*device_) device_.waitIdle();
}

void VulkanAPI::collectGarbage(bool all)
{
    // beginFrame 에서 fence 를 기다린 시점: 번호 <= frameNumber_ - framesInFlight 인 프레임은 모두 완료
    const uint64_t n = frames_.size();
    auto done = [&](uint64_t frame) { return all || (frameNumber_ >= n && frame <= frameNumber_ - n); };

    while (!retired_.empty() && done(retired_.front().frame))
        retired_.pop_front();   // 여기서 Vulkan 객체 파괴
    while (!slotReleases_.empty() && done(slotReleases_.front().frame))
    {
        slotReleases_.front().pool->push_back(slotReleases_.front().index);
        slotReleases_.pop_front();
    }
}

// ===========================================================================
// Bindless
// ===========================================================================
uint32_t VulkanAPI::allocateSlot(std::vector<uint32_t>& pool, const char* what)
{
    if (pool.empty()) throw std::runtime_error(std::format("Bindless {} slots exhausted", what));
    const uint32_t index = pool.back();
    pool.pop_back();
    return index;
}

void VulkanAPI::releaseSlot(std::vector<uint32_t>& pool, uint32_t index, uint32_t max)
{
    if (index >= max) throw std::out_of_range("Invalid bindless index");
    slotReleases_.push_back({ frameNumber_, &pool, index });
}

void VulkanAPI::writeDescriptor(uint32_t binding, uint32_t index, vk::DescriptorType type, const vk::DescriptorImageInfo& info)
{
    device_.updateDescriptorSets(vk::WriteDescriptorSet{
        .dstSet = *bindlessSet_, .dstBinding = binding, .dstArrayElement = index,
        .descriptorCount = 1, .descriptorType = type, .pImageInfo = &info }, nullptr);
}

uint32_t VulkanAPI::registerTexture(vk::ImageView view, vk::ImageLayout layout)
{
    const uint32_t index = allocateSlot(freeTextureSlots_, "texture");
    writeDescriptor(kBindingSampledImages, index, vk::DescriptorType::eSampledImage, { .imageView = view, .imageLayout = layout });
    return index;
}

uint32_t VulkanAPI::registerStorageImage(vk::ImageView view)
{
    const uint32_t index = allocateSlot(freeStorageSlots_, "storage image");
    writeDescriptor(kBindingStorageImages, index, vk::DescriptorType::eStorageImage,
                    { .imageView = view, .imageLayout = vk::ImageLayout::eGeneral });
    return index;
}

uint32_t VulkanAPI::registerSampler(vk::Sampler sampler)
{
    const uint32_t index = allocateSlot(freeSamplerSlots_, "sampler");
    writeDescriptor(kBindingSamplers, index, vk::DescriptorType::eSampler, { .sampler = sampler });
    return index;
}

void VulkanAPI::releaseTexture(uint32_t index)      { releaseSlot(freeTextureSlots_, index, maxBindlessImages_); }
void VulkanAPI::releaseStorageImage(uint32_t index) { releaseSlot(freeStorageSlots_, index, maxBindlessImages_); }
void VulkanAPI::releaseSampler(uint32_t index)      { releaseSlot(freeSamplerSlots_, index, maxBindlessSamplers_); }

// ===========================================================================
// Resources
// ===========================================================================
uint32_t VulkanAPI::findMemoryType(uint32_t typeBits, vk::MemoryPropertyFlags required, vk::MemoryPropertyFlags preferred) const
{
    for (const auto want : { required | preferred, required })
        for (uint32_t i = 0; i < memoryProperties_.memoryTypeCount; ++i)
            if ((typeBits & (1u << i)) && (memoryProperties_.memoryTypes[i].propertyFlags & want) == want)
                return i;
    throw std::runtime_error("No suitable memory type");
}

Buffer VulkanAPI::createBuffer(vk::DeviceSize size, vk::BufferUsageFlags usage,
                               vk::MemoryPropertyFlags required, vk::MemoryPropertyFlags preferred,
                               std::string_view debugName)
{
    if (size == 0) throw std::invalid_argument("createBuffer(): size must be > 0");

    Buffer b;
    b.size   = size;
    b.buffer = vk::raii::Buffer(device_, vk::BufferCreateInfo{
        .size = size, .usage = usage | vk::BufferUsageFlagBits::eShaderDeviceAddress,
        .sharingMode = vk::SharingMode::eExclusive });

    const auto req = b.buffer.getMemoryRequirements();
    const uint32_t typeIndex = findMemoryType(req.memoryTypeBits, required, preferred);
    const vk::MemoryAllocateFlagsInfo flagsInfo{ .flags = vk::MemoryAllocateFlagBits::eDeviceAddress };
    b.memory = vk::raii::DeviceMemory(device_, vk::MemoryAllocateInfo{
        .pNext = &flagsInfo, .allocationSize = req.size, .memoryTypeIndex = typeIndex });
    b.buffer.bindMemory(*b.memory, 0);
    b.address = device_.getBufferAddress(vk::BufferDeviceAddressInfo{ .buffer = *b.buffer });

    if (memoryProperties_.memoryTypes[typeIndex].propertyFlags & vk::MemoryPropertyFlagBits::eHostVisible)
        b.mapped = static_cast<std::byte*>(b.memory.mapMemory(0, size));

    setDebugName(*b.buffer, debugName);
    return b;
}

Image VulkanAPI::createImage(const vk::ImageCreateInfo& info, std::string_view debugName)
{
    if (info.format == vk::Format::eUndefined) throw std::invalid_argument("createImage(): format is eUndefined");

    Image img;
    img.format      = info.format;
    img.extent      = info.extent;
    img.aspect      = aspectOf(info.format);
    img.mipLevels   = info.mipLevels;
    img.arrayLayers = info.arrayLayers;
    img.image       = vk::raii::Image(device_, info);

    const auto req = img.image.getMemoryRequirements();
    img.memory = vk::raii::DeviceMemory(device_, vk::MemoryAllocateInfo{
        .allocationSize  = req.size,
        .memoryTypeIndex = findMemoryType(req.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal, {}) });
    img.image.bindMemory(*img.memory, 0);

    vk::ImageViewType viewType = vk::ImageViewType::e2D;
    if (info.imageType == vk::ImageType::e3D)      viewType = vk::ImageViewType::e3D;
    else if (info.imageType == vk::ImageType::e1D) viewType = info.arrayLayers > 1 ? vk::ImageViewType::e1DArray : vk::ImageViewType::e1D;
    else if (info.arrayLayers > 1)                 viewType = vk::ImageViewType::e2DArray;
    img.view = vk::raii::ImageView(device_, vk::ImageViewCreateInfo{
        .image = *img.image, .viewType = viewType, .format = info.format, .subresourceRange = img.fullRange() });

    setDebugName(*img.image, debugName);
    return img;
}

vk::raii::ShaderModule VulkanAPI::createShaderModule(std::span<const uint32_t> spirv, std::string_view debugName)
{
    if (spirv.empty()) throw std::invalid_argument("createShaderModule(): SPIR-V is empty");
    vk::raii::ShaderModule module(device_, vk::ShaderModuleCreateInfo{ .codeSize = spirv.size_bytes(), .pCode = spirv.data() });
    setDebugName(*module, debugName);
    return module;
}

// ===========================================================================
// Upload
// ===========================================================================
void VulkanAPI::immediateSubmit(const std::function<void(vk::CommandBuffer)>& record)
{
    immCmd_.reset();
    immCmd_.begin(vk::CommandBufferBeginInfo{ .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit });

    // 이전 제출(진행 중인 프레임 포함)의 접근이 끝난 뒤 전송하도록
    const vk::MemoryBarrier2 before{
        .srcStageMask  = vk::PipelineStageFlagBits2::eAllCommands, .srcAccessMask = vk::AccessFlagBits2::eMemoryWrite,
        .dstStageMask  = vk::PipelineStageFlagBits2::eAllCommands,
        .dstAccessMask = vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite };
    immCmd_.pipelineBarrier2(vk::DependencyInfo{ .memoryBarrierCount = 1, .pMemoryBarriers = &before });

    record(*immCmd_);

    // 이후 제출에서 결과가 보이도록
    const vk::MemoryBarrier2 after{
        .srcStageMask  = vk::PipelineStageFlagBits2::eAllCommands, .srcAccessMask = vk::AccessFlagBits2::eMemoryWrite,
        .dstStageMask  = vk::PipelineStageFlagBits2::eAllCommands,
        .dstAccessMask = vk::AccessFlagBits2::eMemoryRead | vk::AccessFlagBits2::eMemoryWrite };
    immCmd_.pipelineBarrier2(vk::DependencyInfo{ .memoryBarrierCount = 1, .pMemoryBarriers = &after });
    immCmd_.end();

    const vk::CommandBufferSubmitInfo cmdInfo{ .commandBuffer = *immCmd_ };
    queue_.submit2(vk::SubmitInfo2{ .commandBufferInfoCount = 1, .pCommandBufferInfos = &cmdInfo }, *immFence_);
    (void)device_.waitForFences(*immFence_, vk::True, kNoTimeout);
    device_.resetFences(*immFence_);
}

void VulkanAPI::uploadBuffer(const Buffer& dst, vk::DeviceSize offset, std::span<const std::byte> data)
{
    if (data.empty()) return;
    if (offset + data.size() > dst.size) throw std::out_of_range("uploadBuffer(): write exceeds buffer size");

    if (dst.mapped)
    {
        std::memcpy(dst.mapped + offset, data.data(), data.size());   // host-coherent 권장 (아니면 flush 필요)
        return;
    }

    const Buffer staging = createBuffer(data.size(), vk::BufferUsageFlagBits::eTransferSrc,
                                        vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
    std::memcpy(staging.mapped, data.data(), data.size());
    immediateSubmit([&](vk::CommandBuffer cmd) {
        cmd.copyBuffer(*staging, *dst, vk::BufferCopy{ .srcOffset = 0, .dstOffset = offset, .size = data.size() });
    });
}

void VulkanAPI::uploadImage(const Image& dst, std::span<const std::byte> data, vk::ImageLayout finalLayout)
{
    if (dst.aspect != vk::ImageAspectFlagBits::eColor) throw std::invalid_argument("uploadImage(): only color images are supported");
    const uint64_t expected = uint64_t(dst.extent.width) * dst.extent.height * dst.extent.depth * vk::blockSize(dst.format);
    if (data.size() != expected)
        throw std::invalid_argument(std::format("uploadImage(): expected {} bytes, got {}", expected, data.size()));

    const Buffer staging = createBuffer(data.size(), vk::BufferUsageFlagBits::eTransferSrc,
                                        vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
    std::memcpy(staging.mapped, data.data(), data.size());

    immediateSubmit([&](vk::CommandBuffer cmd) {
        imageBarrier(cmd, *dst, dst.fullRange(), scope::Discard, scope::TransferDst);
        cmd.copyBufferToImage(*staging, *dst, vk::ImageLayout::eTransferDstOptimal, vk::BufferImageCopy{
            .bufferOffset     = 0,
            .imageSubresource = { dst.aspect, 0, 0, 1 },
            .imageExtent      = dst.extent });
        imageBarrier(cmd, *dst, dst.fullRange(), scope::TransferDst,
                     { scope::kAllShaders, vk::AccessFlagBits2::eShaderRead, finalLayout });
    });
}

} // namespace ffd::gfx
