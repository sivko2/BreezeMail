cmake_minimum_required(VERSION 3.21)
project(aitest LANGUAGES C CXX)

# Compares small local language models at labelling mails, with the code of BreezeMail. A
# developer tool, not part of the application.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(../../cmake/Llama.cmake)
find_package(Qt6 REQUIRED COMPONENTS Core)
qt_standard_project_setup()
# Next to the DLLs of llama.cpp
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
qt_add_executable(aitest main.cpp
    ../../src/LabelPrompt.h ../../src/LabelPrompt.cpp
    ../../src/DraftPrompt.h ../../src/DraftPrompt.cpp
    ../../src/LabelModel.h ../../src/LabelModel.cpp
    ../../src/MailLanguage.h ../../src/MailLanguage.cpp
    ../../src/LocalModel.h ../../src/LocalModel.cpp
    ../../src/SecureMemory.h ../../src/SecureMemory.cpp)
target_include_directories(aitest PRIVATE ../../src)
target_compile_definitions(aitest PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
add_dependencies(aitest ggml-cpu ggml-vulkan)
target_link_libraries(aitest PRIVATE Qt6::Core llama ggml ggml-base elscore psapi)
