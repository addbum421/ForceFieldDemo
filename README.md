
# Force Field Demo 


## About 
Force Field Demo는 3DGS 렌더링과 3DGS 모델에 물리 효과 적용을 위한 프로젝트입니다. 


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

GLFW, GLM and Dear ImGui는 CMake 첫 구성시 자동으로 FetchContent로 불러옵니다.


## Model File

데모에서 사용하는 모델은 [gaussian-splatting](https://github.com/graphdeco-inria/gaussian-splatting)의 flowers 30000 iteration 결과 모델입니다.

모델 전체 다운이 아닌 단일 파일은 구글 드라이브 [download](https://drive.google.com/file/d/187oJU8l5mZOSIl43qtyuZG_eRCmEGSUD/view?usp=sharing)에 저장합니다.  

빌드시 해당 파일을 다운로드 후 `ForceFieldDemo/assets/` 위치에 `point_cloud.ply` 저장하면 됩니다.


## Build

이 프로젝트 빌드를 위해, 위 모든 요구사항이 충족된 상황에서 각 IDE를 통해 불러와 빌드 할 수 있습니다.

라이브러이는 설치가 되어 있지 않는 경우에만 불러옵니다. (CMake 설정에 따라 다를 수 있습니다.)

예제 CMake User Preset Configure는 `CMakeUserPresets.json.example`에 있습니다. 

필요시 빌드 환경에 맞는 구성을 복사하여 `CMakeUserPresets.json`으로 사용시 빌드 가능합니다.

한 프리셋 파일에 여러 빌드 구성이 정의시 첫 로드시에 에러 메세지가 발생가능하나, 에러 이후 진행 가능합니다.

빌드 또는 실행전 Model File 부분을 진행하셔야 3DGS 파일을 정상적으로 불러옵니다.


### Visual Studio (C++ Cmake tools included). 

Open Visual studio -> Project Open -> 이 프로젝트 디렉토리에서 `CMakeLists.txt` 선택


## Editor 조작 

실행시 에디터에서 오브젝트 위치 조정과 각 물리 계수 조절이 가능합니다. 

Test Cube 좌표 및 원형 힘 크기 조절, 바람 세기 등 조절을 통해 각 상황에 맞도록 오브젝트 배치 및 강도 조절이 가능합니다.

실행 중 WASD로 카메라 이동 및, 마우스 우클릭 중 카메라 회전이 가능합니다.




