# AGENTS.md

C++23 / Vulkan 1.3 real-time demo: mesh + 3D Gaussian Splatting rendering with physics-driven force fields.
Background papers are in `reference/`.

## Build

Needs CMake ≥ 3.28, Ninja, a C++23 compiler, and the Vulkan SDK (`VULKAN_SDK` set; provides `slangc`).

```sh
cp CMakeUserPresets.json.example CMakeUserPresets.json   # machine-specific presets, gitignored
cmake --preset debug-arm64        # or debug / debug-linux / debug-msvc
cmake --build build/cmake-build-debug-arm64
./build/cmake-build-debug-arm64/bin/ForceFieldDemo
```

- No test suite. Verify a change by building without new warnings and running without validation-layer errors
  (debug builds enable `VK_LAYER_KHRONOS_validation`).
- glfw, glm, imgui and tinygltf are fetched via `FetchContent` into `lib/`. Never edit `lib/`. To change a
  version, edit its `GIT_TAG`, delete `lib/<name>` and reconfigure (`FETCHCONTENT_UPDATES_DISCONNECTED` is ON).
- Sources under `src/` and shaders under `src/shaders/` are globbed (`CONFIGURE_DEPENDS`). New files need no CMake edit.

## Layout

```
src/runtime/    ForceFieldApp (main loop), FrameContext, GameObject
src/render/     Window (GLFW), Renderer, GraphicsAPI; vulkan/ backend; model/ (Mesh, Gaussian)
src/scene/      Scene, Transform
src/physics/    World (force-field simulation)
src/input/      InputManager
src/general/    reusable utilities (namespace lge): generational handles, HandleContainer, optional_ref, tmp/
src/shaders/    Slang shaders
```

## Conventions

- Namespace `ffd` for project code, `lge` for `src/general/`.
- `#ifndef FORCEFIELDDEMO_<NAME>_HPP` include guards; includes are relative to `src/`.
- Allman braces. `PascalCase` types, `camelCase` functions, `member_` private fields, `kName` constants.
  `src/general/` uses STL-style `snake_case`.
- Vulkan via `vulkan_raii.hpp`. `VULKAN_HPP_NO_CONSTRUCTORS` is global, so build `vk::` structs with
  designated initializers.
- Include `render/vulkan/vulkan_requirement.hpp` (Vulkan before GLFW) rather than `<GLFW/glfw3.h>` directly.
- macOS/MoltenVK portability code goes behind `FFD_PLATFORM_APPLE`.
- Comments may be Korean or English; match the surrounding code.

## Shaders

Slang only. Each `.slang` file compiles to one `<name>.spv` (SPIR-V 1.4) in `FFD_SHADER_DIR` containing all its
`[shader("...")]` entry points, which keep their function names. Pipelines reference stages by those names.

## Do not commit

`build/`, `lib/*`, `CMakeUserPresets.json`, `*.spv`, `imgui.ini`, IDE folders, and splat data (`*.ply`, `*.splat`, `*.spz`).
