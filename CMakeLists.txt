cmake_minimum_required(VERSION 3.28)
project(ForceFieldDemo LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Global settings
# ---------------------------------------------------------------------------
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Single-config generator(Ninja/Makefiles)에서 빌드 타입 미지정 시 Debug
get_property(FFD_IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT FFD_IS_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

# 실행 파일을 generator와 무관하게 build/bin(/<Config>) 아래로 모음
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# ---------------------------------------------------------------------------
# Dependencies
#   Vulkan : Vulkan SDK 필요 (macOS는 MoltenVK 포함 SDK)
#   glfw/glm : 먼저 find_package 로 시스템 설치본을 찾고, 없으면 GitHub 에서
#              lib/<name> 으로 받아 소스 빌드 (빌드 결과는 각 빌드 폴더의 _deps/)
#              항상 소스 빌드를 강제하려면 -DFETCHCONTENT_TRY_FIND_PACKAGE_MODE=NEVER
#   imgui   : fetch 후 개별 빌드 수행하여 link
# ---------------------------------------------------------------------------
find_package(Vulkan 1.3 REQUIRED)
message(STATUS "Vulkan headers version: ${Vulkan_VERSION}")

include(FetchContent)

set(FFD_LIB_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lib)
# 이미 lib/ 에 받아 둔 소스는 매 configure마다 원격 확인하지 않음
set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "" FORCE)

set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
set(TINYGLTF3_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(TINYGLTF3_INSTALL     OFF CACHE BOOL "" FORCE)


FetchContent_Declare(glfw3
        GIT_REPOSITORY https://github.com/glfw/glfw.git
        GIT_TAG        3.4
        GIT_SHALLOW    TRUE
        SOURCE_DIR     ${FFD_LIB_DIR}/glfw
        FIND_PACKAGE_ARGS 3.4 CONFIG      # 시스템 설치본도 target 이름은 glfw
)

FetchContent_Declare(glm
        GIT_REPOSITORY https://github.com/g-truc/glm.git
        GIT_TAG        1.0.1
        GIT_SHALLOW    TRUE
        SOURCE_DIR     ${FFD_LIB_DIR}/glm
        FIND_PACKAGE_ARGS 1.0 CONFIG      # 시스템 설치본도 target 이름은 glm::glm
)

FetchContent_Declare(imgui
        GIT_REPOSITORY  https://github.com/ocornut/imgui.git
        GIT_TAG         master
        GIT_SHALLOW     TRUE
        SOURCE_DIR      ${FFD_LIB_DIR}/imgui
)

FetchContent_Declare(tinygltf
        GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
        GIT_TAG        v3.1.0
        GIT_SHALLOW    TRUE
        SOURCE_DIR     ${FFD_LIB_DIR}/tinygltf
)


FetchContent_MakeAvailable(glfw3 glm imgui tinygltf)

# ---------------------------------------------------------------------------
# Shader compiler (Slang)
# ---------------------------------------------------------------------------
find_program(Vulkan_slang_EXECUTABLE
        NAMES slangc
        HINTS
        "$ENV{VULKAN_SDK}/Bin"
        "$ENV{VULKAN_SDK}/bin"
)
if(Vulkan_slang_EXECUTABLE)
    message(STATUS "Found slang Shader Compiler under ${Vulkan_slang_EXECUTABLE}")
else()
    message(STATUS "Couldn't find slangc. Make sure it is present in Vulkan SDK or set Vulkan_slang_EXECUTABLE manually.")
endif()

set(FFD_SHADER_OUTPUT_DIR ${CMAKE_BINARY_DIR}/shaders)

# 각 .slang 파일을 <name>.spv 로 컴파일.
# -entry 를 지정하지 않으므로 [shader("vertex"/"fragment"/"compute")] 가 붙은
# 모든 entry point가 하나의 SPIR-V 모듈에 포함됨.
function(add_slang_shader_target TARGET)
    cmake_parse_arguments(SHADER "" "" "SOURCES" ${ARGN})
    set(SPV_OUTPUTS "")
    foreach(SRC IN LISTS SHADER_SOURCES)
        get_filename_component(NAME_WE ${SRC} NAME_WE)
        set(SPV ${FFD_SHADER_OUTPUT_DIR}/${NAME_WE}.spv)
        add_custom_command(
                OUTPUT  ${SPV}
                COMMAND ${CMAKE_COMMAND} -E make_directory ${FFD_SHADER_OUTPUT_DIR}
                COMMAND ${Vulkan_slang_EXECUTABLE} ${SRC}
                        -target spirv -profile spirv_1_4 -emit-spirv-directly
                        -fvk-use-entrypoint-name
                        -o ${SPV}
                DEPENDS ${SRC} ${FFD_SHADER_HEADERS}
                COMMENT "Compiling Slang shader ${NAME_WE}.slang"
                VERBATIM
        )
        list(APPEND SPV_OUTPUTS ${SPV})
    endforeach()
    add_custom_target(${TARGET} DEPENDS ${SPV_OUTPUTS})
endfunction()

# ---------------------------------------------------------------------------
# Executable
# ---------------------------------------------------------------------------
file(GLOB_RECURSE FFD_SOURCES CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/*.hpp
        ${CMAKE_CURRENT_SOURCE_DIR}/src/*.h
)
file(GLOB_RECURSE FFD_SHADER_SOURCES CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/*.slang
)
# #include 전용 (.slangh): 단독 컴파일하지 않고, 바뀌면 모든 셰이더를 다시 컴파일
file(GLOB_RECURSE FFD_SHADER_HEADERS CONFIGURE_DEPENDS
        ${CMAKE_CURRENT_SOURCE_DIR}/src/shaders/*.slangh
)

set(FFD_HAS_CPP OFF)
foreach(F IN LISTS FFD_SOURCES)
    if(F MATCHES "\\.cpp$")
        set(FFD_HAS_CPP ON)
    endif()
endforeach()

if(NOT FFD_HAS_CPP)
    message(WARNING "No .cpp sources found under src/. Skipping ForceFieldDemo target.")
    return()
endif()

add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/imgui_demo.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp
)

add_library(tinygltf INTERFACE)



add_executable(ForceFieldDemo ${FFD_SOURCES}
        src/main.cpp
        src/runtime/ForceFieldApp.cpp
        src/runtime/ForceFieldApp.hpp
        src/scene/Scene.cpp
        src/scene/Scene.hpp
        src/render/Renderer.cpp
        src/render/Renderer.hpp
        src/render/model/Mesh.cpp
        src/render/model/Mesh.hpp
        src/input/InputManager.cpp
        src/input/InputManager.hpp
        src/render/vulkan/vulkan_requirement.hpp
        src/render/Window.cpp
        src/render/Window.hpp
        src/render/GraphicsAPI.hpp
        src/general/handle_container.hpp
        src/general/handle.hpp
        src/general/handle_storage_concepts.hpp
        src/general/optional_ref.hpp
        src/render/model/Gaussian.cpp
        src/render/model/Gaussian.hpp
        src/runtime/GameObject/GameObject.cpp
        src/runtime/GameObject/GameObject.hpp
        src/physics/PhysicsManager.cpp
        src/physics/PhysicsManager.hpp
        src/scene/Transform.hpp
        src/general/tmp/type_list.hpp
        src/general/tmp/type_set.hpp
        src/runtime/FrameContext.hpp
        src/editor/Editor.cpp
        src/editor/Editor.hpp
)

target_include_directories(imgui SYSTEM PUBLIC
        ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)

target_link_libraries(imgui PUBLIC glfw Vulkan::Vulkan)

target_include_directories(tinygltf SYSTEM INTERFACE ${tinygltf_SOURCE_DIR})

target_include_directories(ForceFieldDemo PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(ForceFieldDemo PRIVATE
        Vulkan::Vulkan
        glfw
        glm::glm
        imgui
        tinygltf
)

# 실행 위치(IDE working dir)와 무관하게 셰이더/소스 루트를 찾을 수 있도록 경로 전달
target_compile_definitions(ForceFieldDemo PRIVATE
        FFD_SHADER_DIR="${FFD_SHADER_OUTPUT_DIR}"
        FFD_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        GLM_FORCE_DEPTH_ZERO_TO_ONE
        GLM_FORCE_RADIANS
        # vk::* 구조체를 aggregate 로 만들어 designated initializer 사용 (모든 TU 에서 동일해야 함)
        VULKAN_HPP_NO_CONSTRUCTORS
)

if(FFD_SHADER_SOURCES)
    if(NOT Vulkan_slang_EXECUTABLE)
        message(FATAL_ERROR "Slang shaders found in src/shaders but slangc is missing.")
    endif()
    add_slang_shader_target(ForceFieldDemo_shaders SOURCES ${FFD_SHADER_SOURCES})
    add_dependencies(ForceFieldDemo ForceFieldDemo_shaders)
endif()

# ---------------------------------------------------------------------------
# Platform / compiler specifics
# ---------------------------------------------------------------------------
if(MSVC)
    target_compile_options(ForceFieldDemo PRIVATE /W4 /permissive- /utf-8 /Zc:__cplusplus)
    target_compile_definitions(ForceFieldDemo PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT ForceFieldDemo)
else()
    target_compile_options(ForceFieldDemo PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(APPLE)
    # MoltenVK 사용 시 코드에서 VK_KHR_portability_enumeration /
    # VK_KHR_portability_subset 활성화 필요. 분기용 매크로만 제공.
    target_compile_definitions(ForceFieldDemo PRIVATE FFD_PLATFORM_APPLE=1)
endif()
