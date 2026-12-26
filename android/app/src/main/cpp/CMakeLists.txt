cmake_minimum_required(VERSION 3.22.1)
project(anydoll_core LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(ENGINE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../../engine")

add_library(anydoll_core SHARED
    ${ENGINE_ROOT}/robin_core/body.c
    ${ENGINE_ROOT}/robin_core/geom.c
    ${ENGINE_ROOT}/robin_core/live_app.c
    ${ENGINE_ROOT}/robin_core/motion.c
    ${ENGINE_ROOT}/robin_core/motion_ik.c
    ${ENGINE_ROOT}/robin_core/motion_layers.c
    ${ENGINE_ROOT}/robin_core/motion_spring.c
    ${ENGINE_ROOT}/robin_core/pupil.c
    ${ENGINE_ROOT}/robin_core/skirt_touch.c
    ${ENGINE_ROOT}/robin_core/modular_layers.c
    ${ENGINE_ROOT}/robin_core/draw_gl.c
    ${ENGINE_ROOT}/robin_core/meshopt_wrap.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/allocator.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/vcacheoptimizer.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/overdrawoptimizer.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/overdrawanalyzer.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/clusterizer.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/indexgenerator.cpp
    ${ENGINE_ROOT}/third_party/meshoptimizer/vfetchoptimizer.cpp
    ${ENGINE_ROOT}/universal/uni_retarget.c
    ${ENGINE_ROOT}/universal/uni_spring.c
    ${ENGINE_ROOT}/universal/glb_vrm_loader.c
    ${ENGINE_ROOT}/universal/pmx_loader.c
    ${ENGINE_ROOT}/universal/vmd_loader.c
    ${ENGINE_ROOT}/universal/uni_motion_lib.c
    ${ENGINE_ROOT}/universal/anydoll_demo.c
    ${ENGINE_ROOT}/universal/uni_gl.c
    ${ENGINE_ROOT}/bridge/anydoll_engine.c
    ${ENGINE_ROOT}/bridge/android_jni.c
)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

target_include_directories(anydoll_core PRIVATE
    ${ENGINE_ROOT}/robin_core
    ${ENGINE_ROOT}/universal
    ${ENGINE_ROOT}/bridge
    ${ENGINE_ROOT}/third_party/meshoptimizer
)

target_compile_definitions(anydoll_core PRIVATE ANYDOLL_HAS_MESHOPT=1)

target_compile_options(anydoll_core PRIVATE
    -O3
    -ffast-math
    -fvisibility=hidden
    -Wall
    -Wextra
    -Wno-unused-function
    -Wno-misleading-indentation
)

target_link_options(anydoll_core PRIVATE
    -Wl,-z,max-page-size=16384
)

target_link_libraries(anydoll_core
    GLESv3
    EGL
    log
    m
)
