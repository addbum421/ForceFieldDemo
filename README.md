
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
| [GLFW](https://github.com/glfw/glfw) | 3.4 | Window, input, Vulkan surface | Zlib |
| [GLM](https://github.com/g-truc/glm) | 1.0.1 | Math (vector, matrix, quaternion) | MIT (or Happy Bunny License) |
| [Dear ImGui](https://github.com/ocornut/imgui) | master | Debug / editor UI | MIT |

GLFW, GLM and Dear ImGui are fetched into `lib/` automatically by CMake `FetchContent` at configure time.

In this Demo, [gaussian-splatting](https://github.com/graphdeco-inria/gaussian-splatting)'s flowers 30000 iteration model is used.

To test model file only, use this google drive [download](https://drive.google.com/file/d/187oJU8l5mZOSIl43qtyuZG_eRCmEGSUD/view?usp=sharing)

