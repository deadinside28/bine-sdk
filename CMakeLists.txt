# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
cmake_minimum_required(VERSION 3.16)
project(bine_sdk VERSION 0.1.0 LANGUAGES C)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(BINE_SDK_BUILD_TESTS "Build and register CTest ABI/tooling tests" ON)
option(BINE_SDK_BUILD_EXAMPLES "Build standalone SDK examples" ON)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/include/bine/sdk.h")
    set(BINE_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../include/bine/sdk.h")
    set(BINE_SDK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
else()
    message(FATAL_ERROR "Cannot locate include/bine/sdk.h")
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tools/bine-mod-pack.py")
    set(BINE_MOD_PACK_PY "${CMAKE_CURRENT_SOURCE_DIR}/tools/bine-mod-pack.py")
else()
    set(BINE_MOD_PACK_PY "${BINE_SDK_ROOT}/tools/bine-mod-pack.py")
endif()

add_library(bine_sdk INTERFACE)
set_target_properties(bine_sdk PROPERTIES EXPORT_NAME sdk)
add_library(bine::sdk ALIAS bine_sdk)
target_include_directories(bine_sdk INTERFACE
    $<BUILD_INTERFACE:${BINE_SDK_ROOT}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)

install(DIRECTORY "${BINE_SDK_ROOT}/include/bine"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
)
install(TARGETS bine_sdk EXPORT BineSdkTargets)
install(EXPORT BineSdkTargets
    FILE BineSdkTargets.cmake
    NAMESPACE bine::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/BineSdk"
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/BineSdkConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/BineSdkConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/BineSdk"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/BineSdkConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMinorVersion
    ARCH_INDEPENDENT
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/BineSdkConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/BineSdkConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/BineSdk"
)

if(IS_ABSOLUTE "${CMAKE_INSTALL_LIBDIR}")
    set(_bine_pc_dir "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
else()
    set(_bine_pc_dir "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}/pkgconfig")
endif()
if(IS_ABSOLUTE "${CMAKE_INSTALL_INCLUDEDIR}")
    set(_bine_inc_dir "${CMAKE_INSTALL_INCLUDEDIR}")
else()
    set(_bine_inc_dir "${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_INCLUDEDIR}")
endif()
file(RELATIVE_PATH BINE_SDK_PC_PREFIX_REL "${_bine_pc_dir}" "${CMAKE_INSTALL_PREFIX}")
file(RELATIVE_PATH BINE_SDK_PC_INCLUDEDIR_REL "${_bine_pc_dir}" "${_bine_inc_dir}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/bine-sdk.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/bine-sdk.pc"
    @ONLY
)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/bine-sdk.pc"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig"
)

if(EXISTS "${BINE_MOD_PACK_PY}")
    install(PROGRAMS "${BINE_MOD_PACK_PY}"
        DESTINATION "${CMAKE_INSTALL_BINDIR}"
        RENAME bine-mod-pack
    )
endif()

find_path(BINE_VULKAN_INCLUDE_DIR vulkan/vulkan.h)

if(BINE_SDK_BUILD_EXAMPLES)
    set(BINE_EXAMPLES_DIR "${BINE_SDK_ROOT}/examples")
    if(EXISTS "${BINE_EXAMPLES_DIR}/frontend_minimal/main.c")
        add_executable(frontend_minimal "${BINE_EXAMPLES_DIR}/frontend_minimal/main.c")
        target_link_libraries(frontend_minimal PRIVATE bine::sdk)
        target_compile_definitions(frontend_minimal PRIVATE BINE_SDK_STANDALONE)
        set_target_properties(frontend_minimal PROPERTIES
            C_STANDARD 99
            C_STANDARD_REQUIRED ON
            C_EXTENSIONS OFF
        )
        if(NOT MSVC)
            target_compile_options(frontend_minimal PRIVATE -Wall -Wextra -Werror)
        endif()

        add_library(minimal_frontend SHARED "${BINE_EXAMPLES_DIR}/frontend_minimal/main.c")
        target_link_libraries(minimal_frontend PRIVATE bine::sdk)
        set_target_properties(minimal_frontend PROPERTIES
            C_STANDARD 99
            C_STANDARD_REQUIRED ON
            C_EXTENSIONS OFF
        )
        if(NOT MSVC)
            target_compile_options(minimal_frontend PRIVATE -Wall -Wextra -Werror)
        endif()
    endif()

    if(EXISTS "${BINE_EXAMPLES_DIR}/frontend_null/frontend_null.c")
        add_library(bine_frontend_null SHARED "${BINE_EXAMPLES_DIR}/frontend_null/frontend_null.c")
        target_link_libraries(bine_frontend_null PRIVATE bine::sdk)
        set_target_properties(bine_frontend_null PROPERTIES
            C_STANDARD 99
            C_STANDARD_REQUIRED ON
            C_EXTENSIONS OFF
            C_VISIBILITY_PRESET hidden
        )
        if(NOT MSVC)
            target_compile_options(bine_frontend_null PRIVATE -pedantic -Wall -Wextra -Werror)
        endif()
    endif()

    if(BINE_VULKAN_INCLUDE_DIR AND EXISTS "${BINE_EXAMPLES_DIR}/plugin_upscaler_passthrough/plugin.c")
        add_library(bine_plugin_upscaler_passthrough SHARED
            "${BINE_EXAMPLES_DIR}/plugin_upscaler_passthrough/plugin.c"
        )
        target_link_libraries(bine_plugin_upscaler_passthrough PRIVATE bine::sdk)
        target_include_directories(bine_plugin_upscaler_passthrough PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
        set_target_properties(bine_plugin_upscaler_passthrough PROPERTIES
            C_STANDARD 99
            C_STANDARD_REQUIRED ON
            C_EXTENSIONS OFF
            C_VISIBILITY_PRESET hidden
        )
        if(NOT MSVC)
            target_compile_options(bine_plugin_upscaler_passthrough PRIVATE -pedantic -Wall -Wextra -Werror)
        endif()
    endif()

    if(EXISTS "${BINE_EXAMPLES_DIR}/shader_frontend_minimal/CMakeLists.txt")
        add_subdirectory(
            "${BINE_EXAMPLES_DIR}/shader_frontend_minimal"
            "${CMAKE_CURRENT_BINARY_DIR}/examples/shader_frontend_minimal"
        )
    endif()
endif()

if(BINE_SDK_BUILD_TESTS)
    enable_language(CXX)
    include(CheckCSourceCompiles)
    enable_testing()
    find_package(Python3 COMPONENTS Interpreter REQUIRED)

    set(BINE_STANDALONE_HEADERS
        base.h
        sdk.h
        mod_api.h
        dev_inspector.h
        dev_module.h
        frontend.h
        shader_frontend_abi.h
        gpu_vulkan_abi.h
        gpu_resources_abi.h
        gpu_upscale_abi.h
        gpu_render_abi.h
        frame_plugin.h
    )
    set(BINE_VULKAN_HEADERS
        frame_pipeline_sdk.h
        upscaler_backend_abi.h
    )

    foreach(hdr IN LISTS BINE_STANDALONE_HEADERS)
        add_test(NAME "header_c99_${hdr}"
            COMMAND "${CMAKE_C_COMPILER}" -std=c99 -pedantic -Wall -Wextra -Werror
                "-I${BINE_SDK_ROOT}/include" -fsyntax-only -x c
                "${BINE_SDK_ROOT}/include/bine/${hdr}"
        )
        add_test(NAME "header_cxx20_${hdr}"
            COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -Wall -Wextra -Werror
                "-I${BINE_SDK_ROOT}/include" -fsyntax-only -x c++
                "${BINE_SDK_ROOT}/include/bine/${hdr}"
        )
    endforeach()

    if(BINE_VULKAN_INCLUDE_DIR)
        add_test(NAME "header_c99_vulkan_gpu_vulkan_abi.h"
            COMMAND "${CMAKE_C_COMPILER}" -std=c99 -pedantic -Wall -Wextra -Werror
                -DBINE_GPU_VULKAN_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c "${BINE_SDK_ROOT}/include/bine/gpu_vulkan_abi.h"
        )
        add_test(NAME "header_cxx20_vulkan_gpu_vulkan_abi.h"
            COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -Wall -Wextra -Werror
                -DBINE_GPU_VULKAN_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c++ "${BINE_SDK_ROOT}/include/bine/gpu_vulkan_abi.h"
        )
        add_test(NAME "header_c99_vulkan_gpu_resources_abi.h"
            COMMAND "${CMAKE_C_COMPILER}" -std=c99 -pedantic -Wall -Wextra -Werror
                -DBINE_GPU_RESOURCES_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c "${BINE_SDK_ROOT}/include/bine/gpu_resources_abi.h"
        )
        add_test(NAME "header_cxx20_vulkan_gpu_resources_abi.h"
            COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -Wall -Wextra -Werror
                -DBINE_GPU_RESOURCES_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c++ "${BINE_SDK_ROOT}/include/bine/gpu_resources_abi.h"
        )
        add_test(NAME "header_c99_vulkan_gpu_upscale_abi.h"
            COMMAND "${CMAKE_C_COMPILER}" -std=c99 -pedantic -Wall -Wextra -Werror
                -DBINE_GPU_UPSCALE_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c "${BINE_SDK_ROOT}/include/bine/gpu_upscale_abi.h"
        )
        add_test(NAME "header_cxx20_vulkan_gpu_upscale_abi.h"
            COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -Wall -Wextra -Werror
                -DBINE_GPU_UPSCALE_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c++ "${BINE_SDK_ROOT}/include/bine/gpu_upscale_abi.h"
        )
        add_test(NAME "header_c99_vulkan_gpu_render_abi.h"
            COMMAND "${CMAKE_C_COMPILER}" -std=c99 -pedantic -Wall -Wextra -Werror
                -DBINE_GPU_RENDER_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c "${BINE_SDK_ROOT}/include/bine/gpu_render_abi.h"
        )
        add_test(NAME "header_cxx20_vulkan_gpu_render_abi.h"
            COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -Wall -Wextra -Werror
                -DBINE_GPU_RENDER_ABI_INCLUDE_VULKAN=1
                "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                -fsyntax-only -x c++ "${BINE_SDK_ROOT}/include/bine/gpu_render_abi.h"
        )
        foreach(hdr IN LISTS BINE_VULKAN_HEADERS)
            add_test(NAME "header_c99_${hdr}"
                COMMAND "${CMAKE_C_COMPILER}" -std=c99 -pedantic -Wall -Wextra -Werror
                    "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                    -fsyntax-only -x c "${BINE_SDK_ROOT}/include/bine/${hdr}"
            )
            add_test(NAME "header_cxx20_${hdr}"
                COMMAND "${CMAKE_CXX_COMPILER}" -std=c++20 -Wall -Wextra -Werror
                    "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                    -fsyntax-only -x c++ "${BINE_SDK_ROOT}/include/bine/${hdr}"
            )
        endforeach()
    endif()

    set(CMAKE_REQUIRED_FLAGS "-m32")
    check_c_source_compiles("#include <stdint.h>\nint main(void) { return (int)sizeof(void*); }\n"
        BINE_SDK_HAVE_M32)
    set(CMAKE_REQUIRED_FLAGS "")

    if(BINE_SDK_HAVE_M32)
        foreach(hdr IN LISTS BINE_STANDALONE_HEADERS)
            add_test(NAME "header_m32_c99_${hdr}"
                COMMAND "${CMAKE_C_COMPILER}" -m32 -std=c99 -pedantic -Wall -Wextra -Werror
                    "-I${BINE_SDK_ROOT}/include" -fsyntax-only -x c
                    "${BINE_SDK_ROOT}/include/bine/${hdr}"
            )
        endforeach()
        if(BINE_VULKAN_INCLUDE_DIR)
            foreach(hdr IN LISTS BINE_VULKAN_HEADERS)
                add_test(NAME "header_m32_c99_${hdr}"
                    COMMAND "${CMAKE_C_COMPILER}" -m32 -std=c99 -pedantic -Wall -Wextra -Werror
                        "-I${BINE_SDK_ROOT}/include" "-I${BINE_VULKAN_INCLUDE_DIR}"
                        -fsyntax-only -x c "${BINE_SDK_ROOT}/include/bine/${hdr}"
                )
            endforeach()
        endif()
    endif()

    add_executable(bine_sdk_abi_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sdk_abi.c")
    target_link_libraries(bine_sdk_abi_test PRIVATE bine::sdk)
    set_target_properties(bine_sdk_abi_test PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(NOT MSVC)
        target_compile_options(bine_sdk_abi_test PRIVATE -pedantic -Wall -Wextra -Werror)
    endif()
    if(BINE_VULKAN_INCLUDE_DIR)
        target_compile_definitions(bine_sdk_abi_test PRIVATE BINE_HAVE_VULKAN_HEADERS=1)
        target_include_directories(bine_sdk_abi_test PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
    endif()
    if(NOT WIN32)
        target_link_libraries(bine_sdk_abi_test PRIVATE dl)
    endif()

    add_executable(bine_sdk_abi_cxx_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_sdk_abi.cpp")
    target_link_libraries(bine_sdk_abi_cxx_test PRIVATE bine::sdk)
    set_target_properties(bine_sdk_abi_cxx_test PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    if(NOT MSVC)
        target_compile_options(bine_sdk_abi_cxx_test PRIVATE -Wall -Wextra -Werror)
    endif()
    if(BINE_VULKAN_INCLUDE_DIR)
        target_compile_definitions(bine_sdk_abi_cxx_test PRIVATE BINE_HAVE_VULKAN_HEADERS=1)
        target_include_directories(bine_sdk_abi_cxx_test PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
    endif()

    set(BINE_ABI_TEST_ARG1 "")
    set(BINE_ABI_TEST_ARG2 "")
    set(BINE_ABI_TEST_ARG3 "")
    if(TARGET bine_plugin_upscaler_passthrough)
        set(BINE_ABI_TEST_ARG1 "$<TARGET_FILE:bine_plugin_upscaler_passthrough>")
    endif()
    if(TARGET bine_frontend_null)
        set(BINE_ABI_TEST_ARG2 "$<TARGET_FILE:bine_frontend_null>")
    endif()
    if(TARGET bine_shader_frontend_minimal)
        set(BINE_ABI_TEST_ARG3 "$<TARGET_FILE:bine_shader_frontend_minimal>")
    endif()
    add_test(NAME sdk_abi_c99
        COMMAND bine_sdk_abi_test
            "${BINE_ABI_TEST_ARG1}"
            "${BINE_ABI_TEST_ARG2}"
            "${BINE_ABI_TEST_ARG3}"
    )
    add_test(NAME sdk_abi_cxx20 COMMAND bine_sdk_abi_cxx_test)

    add_executable(bine_gpu_resources_abi_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gpu_resources_abi.c")
    target_link_libraries(bine_gpu_resources_abi_test PRIVATE bine::sdk)
    set_target_properties(bine_gpu_resources_abi_test PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(NOT MSVC)
        target_compile_options(bine_gpu_resources_abi_test PRIVATE -pedantic -Wall -Wextra -Werror)
    endif()
    if(BINE_VULKAN_INCLUDE_DIR)
        target_compile_definitions(bine_gpu_resources_abi_test PRIVATE BINE_HAVE_VULKAN_HEADERS=1)
        target_include_directories(bine_gpu_resources_abi_test PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
    endif()
    add_test(NAME gpu_resources_abi_c99 COMMAND bine_gpu_resources_abi_test)

    add_executable(bine_gpu_vulkan_abi_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gpu_vulkan_abi.c")
    target_link_libraries(bine_gpu_vulkan_abi_test PRIVATE bine::sdk)
    set_target_properties(bine_gpu_vulkan_abi_test PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(NOT MSVC)
        target_compile_options(bine_gpu_vulkan_abi_test PRIVATE -pedantic -Wall -Wextra -Werror)
    endif()
    if(BINE_VULKAN_INCLUDE_DIR)
        target_compile_definitions(bine_gpu_vulkan_abi_test PRIVATE BINE_HAVE_VULKAN_HEADERS=1)
        target_include_directories(bine_gpu_vulkan_abi_test PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
    endif()
    add_test(NAME gpu_vulkan_abi_c99 COMMAND bine_gpu_vulkan_abi_test)

    add_executable(bine_gpu_upscale_abi_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gpu_upscale_abi.c")
    target_link_libraries(bine_gpu_upscale_abi_test PRIVATE bine::sdk)
    set_target_properties(bine_gpu_upscale_abi_test PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(NOT MSVC)
        target_compile_options(bine_gpu_upscale_abi_test PRIVATE -pedantic -Wall -Wextra -Werror)
    endif()
    if(BINE_VULKAN_INCLUDE_DIR)
        target_compile_definitions(bine_gpu_upscale_abi_test PRIVATE BINE_HAVE_VULKAN_HEADERS=1)
        target_include_directories(bine_gpu_upscale_abi_test PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
    endif()
    add_test(NAME gpu_upscale_abi_c99 COMMAND bine_gpu_upscale_abi_test)

    add_executable(bine_gpu_render_abi_test "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_gpu_render_abi.c")
    target_link_libraries(bine_gpu_render_abi_test PRIVATE bine::sdk)
    set_target_properties(bine_gpu_render_abi_test PROPERTIES
        C_STANDARD 99
        C_STANDARD_REQUIRED ON
        C_EXTENSIONS OFF
    )
    if(NOT MSVC)
        target_compile_options(bine_gpu_render_abi_test PRIVATE -pedantic -Wall -Wextra -Werror)
    endif()
    if(BINE_VULKAN_INCLUDE_DIR)
        target_compile_definitions(bine_gpu_render_abi_test PRIVATE BINE_HAVE_VULKAN_HEADERS=1)
        target_include_directories(bine_gpu_render_abi_test PRIVATE "${BINE_VULKAN_INCLUDE_DIR}")
    endif()
    add_test(NAME gpu_render_abi_c99 COMMAND bine_gpu_render_abi_test)

    if(TARGET frontend_minimal)
        add_test(NAME example_frontend_minimal COMMAND frontend_minimal)
    endif()

    if(EXISTS "${BINE_MOD_PACK_PY}" AND EXISTS "${BINE_SDK_ROOT}/examples/mods/05-package-signed")
        add_test(NAME bine_mod_pack_ed25519
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mod_pack.py"
                --tool "${BINE_MOD_PACK_PY}"
                --signed-example "${BINE_SDK_ROOT}/examples/mods/05-package-signed"
        )
    endif()
endif()
