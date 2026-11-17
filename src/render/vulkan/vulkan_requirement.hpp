#ifndef FORCEFIELDDEMO_VULKAN_REQUIREMENT_HPP
#define FORCEFIELDDEMO_VULKAN_REQUIREMENT_HPP

// vulkan 헤더가 GLFW 보다 먼저 와야 glfwCreateWindowSurface 가 선언된다.
#include <vulkan/vulkan_raii.hpp>
#include <GLFW/glfw3.h>

#include <cstdint>
#include <iostream>
#include <vector>

#ifdef NDEBUG
inline constexpr bool enableValidationLayers = false;
#else
inline constexpr bool enableValidationLayers = true;
#endif

namespace ffd
{

inline constexpr const char* kValidationLayerName = "VK_LAYER_KHRONOS_validation";

// GLFW 가 요구하는 surface 확장 + (디버그 빌드) debug utils
inline std::vector<const char*> getRequiredInstanceExtensions()
{
    uint32_t glfwExtensionCount = 0;
    const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

    std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);

    if constexpr (enableValidationLayers)
    {
        extensions.push_back(vk::EXTDebugUtilsExtensionName);
    }

    return extensions;
}

inline VKAPI_ATTR vk::Bool32 VKAPI_CALL debugCallback(vk::DebugUtilsMessageSeverityFlagBitsEXT       severity,
                                                      vk::DebugUtilsMessageTypeFlagsEXT              type,
                                                      const vk::DebugUtilsMessengerCallbackDataEXT * pCallbackData,
                                                      [[maybe_unused]] void *                        pUserData)
{
    std::cerr << "validation layer [" << to_string(severity) << "] type " << to_string(type)
              << " msg: " << pCallbackData->pMessage << std::endl;

    return vk::False;
}

} // namespace ffd

#endif //FORCEFIELDDEMO_VULKAN_REQUIREMENT_HPP
