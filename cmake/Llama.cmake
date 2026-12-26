# llama.cpp (MIT license) runs the local language models on the graphics card (Vulkan) or the processor. No network code.
# The source is downloaded once at configure time and checked. To use a local copy instead:
# -DFETCHCONTENT_SOURCE_DIR_LLAMA=<folder>
include(FetchContent)

FetchContent_Declare(llama
    URL https://github.com/ggml-org/llama.cpp/archive/5090ef2882aa8c665218b633b840ef48afd186c0.tar.gz
    URL_HASH SHA256=3b230dbffd305a90c44c321115693bd22982bf438c45766a9d85d4a00c2e4d77)

# Vulkan without its SDK: the headers, and an import library for the few functions that are linked.
# The shader compiler is built by llama.cpp itself, from sources with fixed checksums.
FetchContent_Declare(vulkan_headers
    URL https://github.com/KhronosGroup/Vulkan-Headers/archive/refs/tags/v1.4.372.tar.gz
    URL_HASH SHA256=836b7b577972bbc7b263a0f42471dae3763f73b1c9936c07995abf53daaaa182
    SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(vulkan_headers)
set(_vulkan_def "${CMAKE_BINARY_DIR}/vulkan-1.def")
set(_vulkan_lib "${CMAKE_BINARY_DIR}/vulkan-1.lib")

if(MSVC)
    file(WRITE "${_vulkan_def}" "LIBRARY vulkan-1.dll\nEXPORTS\n    vkGetInstanceProcAddr\n    vkGetDeviceProcAddr\n    vkGetPhysicalDeviceFeatures2\n    vkCmdCopyBuffer\n")
    execute_process(COMMAND "${CMAKE_AR}" /nologo "/def:${_vulkan_def}" /machine:x64 "/out:${_vulkan_lib}"
        COMMAND_ERROR_IS_FATAL ANY)
endif()

set(Vulkan_INCLUDE_DIR "${vulkan_headers_SOURCE_DIR}/include" CACHE PATH "" FORCE)
set(Vulkan_LIBRARY "${_vulkan_lib}" CACHE FILEPATH "" FORCE)

# Not Qt code: the additional sources of Qt would mix up its groups of files
set(_breeze_automoc ${CMAKE_AUTOMOC})
set(CMAKE_AUTOMOC OFF)
# DLLs, so BreezeMail loads them only when a local model is used (/DELAYLOAD)
set(BUILD_SHARED_LIBS ON)
# The same result on every computer that builds; src/LocalModel checks the processor before the first use
set(GGML_NATIVE OFF)
set(GGML_AVX ON)
set(GGML_AVX2 ON)
set(GGML_BMI2 ON)
set(GGML_FMA ON)
set(GGML_F16C ON)
# Graphics card and processor are DLLs that src/LocalModel loads itself: without Vulkan only the first one is missing
set(GGML_BACKEND_DL ON)
set(GGML_VULKAN ON)
# Own threads instead of another runtime DLL
set(GGML_OPENMP OFF)
set(LLAMA_BUILD_COMMON OFF)
set(LLAMA_BUILD_TESTS OFF)
set(LLAMA_BUILD_TOOLS OFF)
set(LLAMA_BUILD_EXAMPLES OFF)
set(LLAMA_BUILD_SERVER OFF)
set(LLAMA_BUILD_APP OFF)
FetchContent_GetProperties(llama)

if(NOT llama_POPULATED)
    FetchContent_MakeAvailable(llama)
endif()

unset(BUILD_SHARED_LIBS)
# DLLs that belong next to the program
set(BREEZE_LLAMA_DLLS $<TARGET_FILE:llama> $<TARGET_FILE:ggml> $<TARGET_FILE:ggml-base> $<TARGET_FILE:ggml-cpu> $<TARGET_FILE:ggml-vulkan>)
set(CMAKE_AUTOMOC ${_breeze_automoc})
