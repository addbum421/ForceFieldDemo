
# Force Field Demo 


## About 
Force Field Demo is Project for Rendering Mesh, 3DGS model and real time simulation for 3DGS wind movement. 


## Requirements

| Requirement | Version | Notes |
|---|---|---|
| C++ compiler | C++23 | Recent Clang / GCC / MSVC |
| Vulkan | 1.3 | Vulkan SDK with a Vulkan 1.3 capable GPU driver |
| Slang compiler (`slangc`) | - | Included in the Vulkan SDK; compiles `src/shaders/*.slang` to SPIR-V |
| CMake | 3.28+ | |
| Ninja | - | Generator used by `CMakePresets.json` |


## Libraries

| Library | Version | Usage | License |
|---|---|---|---|
| [Vulkan-Headers / Vulkan-Hpp](https://github.com/KhronosGroup/Vulkan-Hpp) | 1.3+ (Vulkan SDK) | Graphics API, C++ RAII bindings | Apache-2.0 |
| [Slang](https://github.com/shader-slang/slang) | Vulkan SDK | Shader language / compiler | Apache-2.0 with LLVM Exception |
| [GLFW](https://github.com/glfw/glfw) | 3.4 | Window, input, Vulkan surface | Zlib |
| [GLM](https://github.com/g-truc/glm) | 1.0.1 | Math (vector, matrix, quaternion) | MIT (or Happy Bunny License) |
| [Dear ImGui](https://github.com/ocornut/imgui) | master | Debug / editor UI | MIT |
| [tinygltf](https://github.com/syoyo/tinygltf) | 3.1.0 | glTF mesh loading | MIT |

GLFW, GLM, Dear ImGui and tinygltf are fetched into `lib/` automatically by CMake `FetchContent` at configure time.
