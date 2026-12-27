cmake_minimum_required(VERSION 3.17)
project(Vulkan2D LANGUAGES C CXX)

option(VK2D_BUILD_TESTS "Build Vulkan renderer integration tests (requires a display)" OFF)
option(VK2D_BUILD_EXAMPLES "Build examples for Vulkan2D" OFF)
option(VK2D_BUILD_SDL "Build SDL3 with VK2D" ON)
option(VK2D_DISABLE_SHADERS "Disable shader support" OFF)
option(VK2D_DISABLE_VECS "Disable Vulkan2D from defining vec2/vec3/vec4" OFF)

# VK2D requires C11 and C++17
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Dependencies
find_package(Vulkan REQUIRED)
if (NOT VK2D_DISABLE_SHADERS)
    set(SLANG_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_GFX OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGD OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGI OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANGRT OFF CACHE BOOL "" FORCE)
    set(SLANG_ENABLE_SLANG_GLSLANG OFF CACHE BOOL "" FORCE)
    set(SLANG_SLANG_LLVM_FLAVOR DISABLE CACHE STRING "" FORCE)
    set(SLANG_ENABLE_SLANGC ON CACHE BOOL "" FORCE)
    set(SLANG_EMBED_CORE_MODULE ON CACHE BOOL "" FORCE)
    add_subdirectory(extern/slang EXCLUDE_FROM_ALL)
else ()
    add_compile_definitions(DISABLE_SHADER_COMPILATION)
endif ()
if (VK2D_BUILD_SDL)
    add_subdirectory(extern/SDL)
    set(EXTRA_INCLUDE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/extern/SDL/include>)
elseif (NOT TARGET SDL3::SDL3)
    find_package(SDL3 CONFIG REQUIRED)
endif ()

# Vulkan2D
add_library(Vulkan2D
        VK2D/src/Buffer.c
        VK2D/src/Camera.c
        VK2D/src/Constants.c
        VK2D/src/DescriptorBuffer.c
        VK2D/src/DescriptorControl.c
        VK2D/src/Gui.c
        VK2D/src/Image.c
        VK2D/src/Initializers.c
        VK2D/src/Logger.c
        VK2D/src/LogicalDevice.c
        VK2D/src/Model.c
        VK2D/src/nuklear.c
        VK2D/src/PhysicalDevice.c
        VK2D/src/Pipeline.c
        VK2D/src/Polygon.c
        VK2D/src/Renderer.c
        VK2D/src/RendererMeta.c
        VK2D/src/RendererResources.c
        VK2D/src/Shader.c
        VK2D/src/ShadowEnvironment.c
        VK2D/src/Texture.c
        VK2D/src/Util.c
        VK2D/src/Validation.c
        VK2D/src/VulkanInterface.c
        VK2D/src/ShaderCompiler.cpp
        extern/VulkanMemoryAllocator/src/VmaUsage.cpp
)

target_include_directories(Vulkan2D
        PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/VK2D/include>
        $<INSTALL_INTERFACE:include>
        ${EXTRA_INCLUDE}
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/extern/VulkanMemoryAllocator/include
)

if (VK2D_DISABLE_VECS)
    target_compile_definitions(Vulkan2D PRIVATE VK2D_DISABLE_VECTOR_TYPES)
endif()

target_compile_features(Vulkan2D PUBLIC cxx_std_17)
target_link_libraries(Vulkan2D
        PUBLIC
        Vulkan::Vulkan
        PRIVATE
        $<$<TARGET_EXISTS:SDL3::SDL3>:SDL3::SDL3>
        $<$<TARGET_EXISTS:SDL3::SDL3-shared>:SDL3::SDL3-shared>
        $<$<TARGET_EXISTS:SDL3::SDL3-static>:SDL3::SDL3-static>
)
if (NOT VK2D_DISABLE_SHADERS)
    target_link_libraries(Vulkan2D PRIVATE slang)
endif ()

if(VK2D_BUILD_EXAMPLES)
    add_subdirectory(examples/main)
    add_subdirectory(examples/gui)
    add_subdirectory(examples/retrolook)
    add_subdirectory(examples/cornershade)
    add_subdirectory(examples/shadowsglsl)
    add_subdirectory(examples/splitscreen)
    add_subdirectory(examples/testing)
    add_custom_target(vk2d_example_assets ALL
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:main>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:gui>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:retrolook>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:cornershade>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:shadowsglsl>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:splitscreen>/assets
            COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:testing_suite>/assets
            COMMENT "Copying assets for Vulkan2D examples"
            VERBATIM)
endif()

if (VK2D_BUILD_TESTS)
    enable_testing()
    add_executable(Vulkan2DRendererTest tests/RendererTest.c)
    target_include_directories(Vulkan2DRendererTest PRIVATE extern/VulkanMemoryAllocator/include)
    target_link_libraries(Vulkan2DRendererTest PRIVATE Vulkan2D SDL3::SDL3)
    if (UNIX)
        target_link_libraries(Vulkan2DRendererTest PRIVATE m)
    endif ()
    add_test(NAME Vulkan2DRenderer COMMAND Vulkan2DRendererTest)
    set_tests_properties(Vulkan2DRenderer PROPERTIES SKIP_RETURN_CODE 77)
    if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_definitions(Vulkan2DRendererTest PRIVATE VK2D_TEST_COUNT_PASSES)
        target_link_options(Vulkan2DRendererTest PRIVATE -Wl,--wrap=vkCmdBeginRenderPass)
        add_executable(Vulkan2DFrameFailureTest tests/FrameFailureTest.c)
        target_include_directories(Vulkan2DFrameFailureTest PRIVATE extern/VulkanMemoryAllocator/include)
        target_link_libraries(Vulkan2DFrameFailureTest PRIVATE Vulkan2D SDL3::SDL3 m)
        target_link_options(Vulkan2DFrameFailureTest PRIVATE
            -Wl,--wrap=vkAcquireNextImageKHR -Wl,--wrap=vkWaitForFences
            -Wl,--wrap=vkResetCommandBuffer -Wl,--wrap=vkBeginCommandBuffer
            -Wl,--wrap=vkQueueSubmit -Wl,--wrap=vkQueuePresentKHR)
        foreach(mode RANGE 1 3)
            add_test(NAME Vulkan2DFrameFailure${mode} COMMAND Vulkan2DFrameFailureTest ${mode})
            set_tests_properties(Vulkan2DFrameFailure${mode} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
        add_executable(Vulkan2DReadbackFailureTest tests/ReadbackFailureTest.c)
        target_link_libraries(Vulkan2DReadbackFailureTest PRIVATE Vulkan2D SDL3::SDL3 m)
        target_link_options(Vulkan2DReadbackFailureTest PRIVATE
            -Wl,--wrap=vkAllocateCommandBuffers -Wl,--wrap=vkBeginCommandBuffer
            -Wl,--wrap=vkEndCommandBuffer -Wl,--wrap=vkQueueSubmit -Wl,--wrap=vkQueueWaitIdle
            -Wl,--wrap=vk2dIRendererFlushUploads)
        foreach(mode RANGE 1 6)
            add_test(NAME Vulkan2DReadbackFailure${mode} COMMAND Vulkan2DReadbackFailureTest ${mode})
            set_tests_properties(Vulkan2DReadbackFailure${mode} PROPERTIES SKIP_RETURN_CODE 77)
        endforeach()
    endif ()
endif ()
