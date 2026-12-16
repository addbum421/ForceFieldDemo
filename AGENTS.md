# AGENTS.md

C++23 / Vulkan 1.3 real-time demo: mesh + 3D Gaussian Splatting rendering with physics-driven force fields.
Background papers are in `reference/`.

## Build

Needs CMake ≥ 3.28, Ninja, a C++23 compiler, and the Vulkan SDK (`VULKAN_SDK` set; provides `slangc`).

```sh
cmake --preset debug              # shared presets: debug / release (CMakePresets.json)
cmake --build build/cmake-build-debug
./build/cmake-build-debug/bin/ForceFieldDemo
```

- Machine-specific presets (e.g. `debug-arm64` → `build/cmake-build-debug-arm64`) go in `CMakeUserPresets.json`,
  which is gitignored; inherit from `debug` / `release` in `CMakePresets.json`.
- No test suite. Verify a change by building without new warnings and running without validation-layer errors
  (debug builds enable `VK_LAYER_KHRONOS_validation`).
- App settings are compile definitions in `CMakeLists.txt` (`target_compile_definitions`), not environment variables:
  `FFD_ASSETS_PATH` (assets dir), `FFD_PLY_FILE_NAME` (PLY inside it), `FFD_MAX_FRAMES` (> 0: exit after n frames
  and print the fps; keep it 0 when committing).
- glfw, glm and imgui are fetched via `FetchContent` into `lib/`. Never edit `lib/`. To change a
  version, edit its `GIT_TAG`, delete `lib/<name>` and reconfigure (`FETCHCONTENT_UPDATES_DISCONNECTED` is ON).
- Sources under `src/` and shaders under `src/shaders/` are globbed (`CONFIGURE_DEPENDS`). New files need no CMake edit.

## Layout

```
src/runtime/    ForceFieldApp (main loop), AppContext, FrameContext
                GameObject/ (GameObject base, CameraController, TestCube, SplatCloud)
src/render/     Window (GLFW), Renderer, GraphicsAPI; vulkan/ backend;
                model/ (Mesh, TestMesh, Gaussian = CPU splats + PLY loader, GaussianBuffers = GPU splats)
src/scene/      Scene (data storage + GameObjects), Transform
src/editor/     Editor (ImGui overlay)
src/input/      InputManager
src/physics/    PhysicsManager (force grid), ForceGrid (grid + SplatPhysics params), VolumeFactor
src/general/    reusable utilities (namespace lge): generational handles, HandleContainer, optional_ref, tmp/
src/shaders/    Slang shaders
```

## Runtime

- `ForceFieldApp` owns `Window`, `Renderer`, `InputManager`, `Editor`, `PhysicsManager`, `Scene` (in that order) and
  an `AppContext` holding references to all of them.
- Frame loop: `pollEvents` → `InputManager::update` → `Scene::tick` → `PhysicsManager::update` →
  `Renderer::setForceField` → `Renderer::drawFrame` (ImGui as overlay).
- Gameplay code is a `GameObject` subclass. Spawn it with `scene.spawn<T>(ctx, args...)`; `init()` runs before the
  loop (or at the end of the frame it was spawned in), `tick(const FrameContext&)` every frame. Reach the modules
  through the protected `window()` / `renderer()` / `input()` / `editor()` / `physics()` / `scene()` accessors.
- Objects are never removed yet, so key bindings that capture `this` (and the Editor's selected object pointer)
  are safe only for that reason.
- Editor: global settings live in `EditorPage`. Per-object UI: override `name()` (listed in the Editor's "Scene" section)
  and `drawInspector()`; use `editTransform(transform, defaults)` (`editor/TransformEditor.hpp`) for
  position / rotation.
- `InputManager` polls GLFW each frame (no key callbacks, so ImGui's callbacks stay intact): `bindPressed` /
  `bindHeld` take `GLFW_KEY_*`; mouse via `isMouseDown`, `mouseDelta`, `setCursorLocked`.
- Mesh data (`Mesh`, `Transform`) lives in `Scene::storage()` and is addressed by generational handles.

## Rendering

- One bindless pipeline layout for every pipeline (`VulkanAPI::pipelineLayout()`); per-draw data goes through push
  constants (≤ 128 bytes) and buffer device addresses. See the header comment in `render/GraphicsAPI.hpp`.
- Submit draws with `renderer.render(mesh, model)` before `drawFrame()`. The draw list is cleared every frame, and
  the mesh must stay alive until that `drawFrame()` returns.
- The mesh pass is the first pass of a frame and clears color + depth; later passes load color. It stores depth
  for the splat pass.
- 3DGS: submit with `renderer.render(gaussianBuffers, model)` (one splat set per frame). Before the mesh pass,
  compute preprocesses splats (cull, 2D covariance, SH color) and radix-sorts them back to front; after it,
  sorted quads are drawn depth-tested against the mesh depth (no depth write, premultiplied alpha).
- The projection flips Y for Vulkan, so front faces are counter-clockwise as seen from outside.
- Destroy GPU resources only after `waitIdle()`, or hand them to `VulkanAPI::retire()`.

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

- C++ structs shared with shaders (`Vertex`, `ModelUniform`, push constants) must match the Slang layout; each
  side has a comment naming its counterpart. Keep them in sync.
- Matrices are uploaded from glm (column-major) as-is; multiply as `mul(M, v)` in Slang.
- Physics: GameObjects submit `ForceSource`s every frame with `physics().addForce()` (e.g. `TestCube`). At a fixed
  60 Hz step each grid cell becomes `cell * damping + Σ force * (1 - damping)`. The splat preprocess integrates every
  splat against the grid: `a = F(x)(1 - αV) - k d - (c0 + βV) v`, with state in `GaussianBuffers` and the volume
  factor V (computed once at load) in `GaussianData::scale.w`.
- `.slangh` files are include-only (`#include "x.slangh"`), not compiled on their own; changing one rebuilds
  every shader.
- Keep subgroup (Wave*) operations out of modules that have vertex/fragment entry points: MoltenVK has no
  subgroup ops in the vertex stage and the validation layer checks the whole module.
- slangc 2026.13 can move a load past a store through the same BDA pointer (in-place `h = p[i]; p[i] = x;`
  read back the new value). Write such results to a separate buffer.

## Do not commit

`build/`, `lib/*`, `CMakeUserPresets.json`, `*.spv`, `imgui.ini`, IDE folders, and splat data (`*.ply`, `*.splat`, `*.spz`).
