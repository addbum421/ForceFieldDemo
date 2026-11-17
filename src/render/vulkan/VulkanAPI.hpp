#ifndef FORCEFIELDDEMO_VULKANAPI_HPP
#define FORCEFIELDDEMO_VULKANAPI_HPP

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#include <vulkan/vulkan_raii.hpp>

#include "render/GraphicsAPI.hpp"

struct GLFWwindow;

namespace ffd::gfx
{

// ---------------------------------------------------------------------------
// VulkanAPI : Vulkan 1.3 렌더링 컨텍스트.
//
//   * instance / debug messenger / surface / physical device / device / queue
//   * swapchain + frames-in-flight (command buffer, 세마포어, fence)
//   * 전역 bindless descriptor set + 공용 pipeline layout
//   * 리소스 생성 헬퍼(Buffer/Image), 동기 업로드(staging)
//   * retire() 를 통한 지연 파괴
//
// 커맨드 기록, 파이프라인 생성, barrier 는 호출자가 vk:: API 로 직접 한다.
// ---------------------------------------------------------------------------
class VulkanAPI
{
public:
    // beginFrame() 이 돌려주는 이번 프레임 정보.
    struct Frame
    {
        vk::CommandBuffer cmd{};          // 기록 중 (bindless set 이 graphics/compute 에 바인딩됨)
        uint64_t          number = 0;     // 단조 증가 프레임 번호
        uint32_t          index  = 0;     // [0, framesInFlight) — per-frame 리소스 인덱스
        uint32_t          imageIndex = 0; // swapchain image index
        vk::Image         image{};        // swapchain image (eUndefined 로 넘겨짐 → endFrame 전 ePresentSrcKHR)
        vk::ImageView     view{};
        vk::Extent2D      extent{};
        vk::Format        format = vk::Format::eUndefined;
    };

    explicit VulkanAPI(GLFWwindow* window, std::string_view appName = "ForceFieldDemo");
    ~VulkanAPI();

    VulkanAPI(const VulkanAPI&)            = delete;
    VulkanAPI& operator=(const VulkanAPI&) = delete;
    VulkanAPI(VulkanAPI&&)                 = delete;
    VulkanAPI& operator=(VulkanAPI&&)      = delete;

    // 인스턴스 생성 시 요청하는 Vulkan API 버전
    static constexpr uint32_t kApiVersion = vk::ApiVersion13;

    // ===== core objects =====
    [[nodiscard]] static constexpr uint32_t       apiVersion()           { return kApiVersion; }
    [[nodiscard]] const vk::raii::Instance&       instance()       const { return instance_; }
    [[nodiscard]] const vk::raii::PhysicalDevice& physicalDevice() const { return physicalDevice_; }
    [[nodiscard]] const vk::raii::Device&         device()         const { return device_; }
    [[nodiscard]] const vk::raii::Queue&          queue()          const { return queue_; }
    [[nodiscard]] uint32_t                        queueFamily()    const { return queueFamily_; }
    [[nodiscard]] const vk::PhysicalDeviceProperties& properties() const { return properties_; }
    [[nodiscard]] std::string_view                driverName()     const { return driverName_; }
    [[nodiscard]] bool                            debugUtilsEnabled() const { return debugUtils_; }

    // ===== swapchain =====
    void createSwapchain(vk::Extent2D extent, vk::PresentModeKHR presentMode = vk::PresentModeKHR::eFifo,
                         uint32_t framesInFlight = 2);
    void recreateSwapchain(vk::Extent2D extent);   // 내부에서 waitIdle. extent 가 0 이면 무시
    [[nodiscard]] vk::Extent2D swapchainExtent()     const { return swapchainExtent_; }
    [[nodiscard]] vk::Format   swapchainFormat()     const { return swapchainFormat_; }
    [[nodiscard]] vk::PresentModeKHR presentMode()   const { return presentMode_; }
    [[nodiscard]] uint32_t     framesInFlight()      const { return static_cast<uint32_t>(frames_.size()); }
    // swapchain 생성 시 요청한 minImageCount (실제 이미지 수는 swapchainImageCount())
    [[nodiscard]] uint32_t     swapchainMinImageCount() const { return swapchainMinImageCount_; }
    [[nodiscard]] uint32_t     swapchainImageCount() const { return static_cast<uint32_t>(swapchainImages_.size()); }

    // ===== frame loop =====
    // nullopt = swapchain 이 out-of-date/suboptimal → recreateSwapchain() 후 다시 시도
    [[nodiscard]] std::optional<Frame> beginFrame();
    void endFrame();   // submit + present
    void waitIdle();

    // ===== bindless =====
    [[nodiscard]] const vk::raii::DescriptorSetLayout& bindlessLayout() const { return bindlessLayout_; }
    [[nodiscard]] vk::DescriptorSet                    bindlessSet()    const { return *bindlessSet_; }
    [[nodiscard]] const vk::raii::PipelineLayout&      pipelineLayout() const { return pipelineLayout_; }
    [[nodiscard]] uint32_t maxBindlessImages()   const { return maxBindlessImages_; }
    [[nodiscard]] uint32_t maxBindlessSamplers() const { return maxBindlessSamplers_; }

    // 슬롯 등록 → 셰이더 배열 인덱스. layout 은 셰이더에서 접근할 때의 이미지 레이아웃.
    [[nodiscard]] uint32_t registerTexture(vk::ImageView view, vk::ImageLayout layout = vk::ImageLayout::eShaderReadOnlyOptimal);
    [[nodiscard]] uint32_t registerStorageImage(vk::ImageView view);
    [[nodiscard]] uint32_t registerSampler(vk::Sampler sampler);
    // 해제는 지연된다 (in-flight 프레임이 끝난 뒤 슬롯 재사용).
    void releaseTexture(uint32_t index);
    void releaseStorageImage(uint32_t index);
    void releaseSampler(uint32_t index);

    // 공용 layout 으로 push constant 기록
    template <typename T>
        requires std::is_trivially_copyable_v<T> && (sizeof(T) <= kMaxPushConstantSize)
    void pushConstants(vk::CommandBuffer cmd, const T& value, uint32_t offset = 0) const
    {
        cmd.pushConstants(*pipelineLayout_, vk::ShaderStageFlagBits::eAll, offset, sizeof(T), &value);
    }

    // ===== resources =====
    // usage 에는 eShaderDeviceAddress 가 자동으로 추가된다. host-visible 메모리면 영구 매핑.
    [[nodiscard]] Buffer createBuffer(vk::DeviceSize size, vk::BufferUsageFlags usage,
                                      vk::MemoryPropertyFlags required, vk::MemoryPropertyFlags preferred = {},
                                      std::string_view debugName = {});
    // device-local 이미지 + 전체 범위 기본 뷰.
    [[nodiscard]] Image createImage(const vk::ImageCreateInfo& info, std::string_view debugName = {});
    [[nodiscard]] vk::raii::ShaderModule createShaderModule(std::span<const uint32_t> spirv, std::string_view debugName = {});

    // ===== upload (동기: 완료까지 대기, 이후 barrier 불필요) =====
    void immediateSubmit(const std::function<void(vk::CommandBuffer)>& record);
    // mapped 면 memcpy, 아니면 staging + copy. dst 는 eTransferDst usage 필요.
    void uploadBuffer(const Buffer& dst, vk::DeviceSize offset, std::span<const std::byte> data);
    // mip0/layer0 전체 업로드 후 finalLayout 으로 전환. dst 는 eTransferDst usage 필요.
    void uploadImage(const Image& dst, std::span<const std::byte> data,
                     vk::ImageLayout finalLayout = vk::ImageLayout::eShaderReadOnlyOptimal);

    // ===== lifetime =====
    // GPU 가 아직 사용 중일 수 있는 객체를 넘기면, 현재까지 제출된 프레임이 모두 끝난 뒤 파괴한다.
    template <typename T>
        requires (!std::is_lvalue_reference_v<T>)
    void retire(T&& object)
    {
        retired_.push_back({ frameNumber_, std::make_unique<RetiredObject<std::remove_cvref_t<T>>>(std::move(object)) });
    }

    template <typename Handle>
    void setDebugName(Handle handle, std::string_view name) const
    {
        if (!debugUtils_ || name.empty()) return;
        const std::string n(name);
        device_.setDebugUtilsObjectNameEXT(vk::DebugUtilsObjectNameInfoEXT{
            .objectType   = Handle::objectType,
            .objectHandle = reinterpret_cast<uint64_t>(static_cast<typename Handle::CType>(handle)),
            .pObjectName  = n.c_str() });
    }

private:
    struct RetiredBase { virtual ~RetiredBase() = default; };
    template <typename T>
    struct RetiredObject final : RetiredBase
    {
        explicit RetiredObject(T&& o) : object(std::move(o)) {}
        T object;
    };
    struct Retired
    {
        uint64_t                     frame;    // 이 번호의 프레임까지 끝나면 파괴 가능
        std::unique_ptr<RetiredBase> object;
    };
    struct SlotRelease
    {
        uint64_t               frame;
        std::vector<uint32_t>* pool;
        uint32_t               index;
    };

    struct FrameData
    {
        vk::raii::CommandPool   pool          = nullptr;
        vk::raii::CommandBuffer cmd           = nullptr;
        vk::raii::Semaphore     imageAcquired = nullptr;
        vk::raii::Fence         inFlight      = nullptr;
    };

    // ===== init =====
    void initInstance(std::string_view appName);
    void initSurface(GLFWwindow* window);
    void pickPhysicalDevice();
    void initDevice();
    void initBindless();
    void initImmediate();
    void initFrames(uint32_t count);
    void buildSwapchain(vk::Extent2D extent);

    // ===== helpers =====
    [[nodiscard]] uint32_t findMemoryType(uint32_t typeBits, vk::MemoryPropertyFlags required,
                                          vk::MemoryPropertyFlags preferred) const;
    [[nodiscard]] uint32_t allocateSlot(std::vector<uint32_t>& pool, const char* what);
    void releaseSlot(std::vector<uint32_t>& pool, uint32_t index, uint32_t max);
    void writeDescriptor(uint32_t binding, uint32_t index, vk::DescriptorType type, const vk::DescriptorImageInfo& info);
    void collectGarbage(bool all);

    // ===== core objects (선언 순서 = 생성 순서, 파괴는 역순) =====
    vk::raii::Context                context_{};
    vk::raii::Instance               instance_       = nullptr;
    vk::raii::DebugUtilsMessengerEXT debugMessenger_ = nullptr;
    vk::raii::SurfaceKHR             surface_        = nullptr;
    vk::raii::PhysicalDevice         physicalDevice_ = nullptr;
    vk::raii::Device                 device_         = nullptr;
    vk::raii::Queue                  queue_          = nullptr;
    uint32_t                         queueFamily_    = 0;
    bool                             debugUtils_     = false;
    vk::PhysicalDeviceProperties     properties_{};
    vk::PhysicalDeviceMemoryProperties memoryProperties_{};
    std::string                      driverName_;

    // bindless
    uint32_t                         maxBindlessImages_   = 0;
    uint32_t                         maxBindlessSamplers_ = 0;
    vk::raii::DescriptorSetLayout    bindlessLayout_ = nullptr;
    vk::raii::DescriptorPool         bindlessPool_   = nullptr;
    vk::raii::DescriptorSet          bindlessSet_    = nullptr;
    vk::raii::PipelineLayout         pipelineLayout_ = nullptr;
    std::vector<uint32_t>            freeTextureSlots_;
    std::vector<uint32_t>            freeStorageSlots_;
    std::vector<uint32_t>            freeSamplerSlots_;

    // immediate (upload) submit
    vk::raii::CommandPool            immPool_  = nullptr;
    vk::raii::CommandBuffer          immCmd_   = nullptr;
    vk::raii::Fence                  immFence_ = nullptr;

    // frames
    std::vector<FrameData>           frames_;
    uint64_t                         frameNumber_ = 0;   // 다음에 제출될 프레임 번호
    bool                             frameActive_ = false;

    // swapchain
    vk::raii::SwapchainKHR           swapchain_ = nullptr;
    vk::Format                       swapchainFormat_ = vk::Format::eUndefined;
    vk::Extent2D                     swapchainExtent_{};
    vk::PresentModeKHR               presentMode_ = vk::PresentModeKHR::eFifo;   // 실제 사용 중인 모드
    uint32_t                         swapchainMinImageCount_ = 0;
    std::vector<vk::Image>           swapchainImages_;
    std::vector<vk::raii::ImageView> swapchainViews_;
    std::vector<vk::raii::Semaphore> renderFinished_;     // swapchain image 별
    uint32_t                         imageIndex_ = 0;
    bool                             swapchainDirty_ = false;

    // deferred destruction (device 보다 먼저 파괴되도록 마지막에 선언)
    std::deque<Retired>              retired_;
    std::deque<SlotRelease>          slotReleases_;
};

} // namespace ffd::gfx

#endif //FORCEFIELDDEMO_VULKANAPI_HPP
