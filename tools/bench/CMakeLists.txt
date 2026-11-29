# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
cmake_minimum_required(VERSION 3.20)
project(mdi_bench LANGUAGES CXX)

# Standalone microbenchmark: not part of the bine runtime or of gpu/CMakeLists.
# The SPIR-V files are generated next to the binary so mdi_bench can be copied
# to a Steam Deck together with its shaders directory.

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(Vulkan REQUIRED)
find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)

set(SHADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_DIR})

set(SHADERS a.vert a.frag b.vert c.vert bc.frag)
set(SHADER_OUTPUTS)
foreach(shader ${SHADERS})
    set(src ${CMAKE_CURRENT_SOURCE_DIR}/shaders/${shader})
    set(out ${SHADER_DIR}/${shader}.spv)
    add_custom_command(
        OUTPUT ${out}
        COMMAND ${GLSLANG_VALIDATOR} -V --target-env vulkan1.1 -o ${out} ${src}
        DEPENDS ${src}
        COMMENT "glslangValidator ${shader}"
        VERBATIM)
    list(APPEND SHADER_OUTPUTS ${out})
endforeach()
add_custom_target(mdi_bench_shaders ALL DEPENDS ${SHADER_OUTPUTS})

add_executable(mdi_bench mdi_bench.cpp)
add_dependencies(mdi_bench mdi_bench_shaders)
target_link_libraries(mdi_bench PRIVATE Vulkan::Vulkan)

# The Deck has a newer glibc than NixOS here; keeping libstdc++/libgcc static
# leaves only the loader and glibc as dynamic dependencies.
target_compile_options(mdi_bench PRIVATE -O2 -g -fno-omit-frame-pointer)
target_link_options(mdi_bench PRIVATE -static-libstdc++ -static-libgcc)

find_program(PATCHELF_EXECUTABLE patchelf)
if(PATCHELF_EXECUTABLE)
    add_custom_command(TARGET mdi_bench POST_BUILD
        COMMAND ${PATCHELF_EXECUTABLE} --remove-rpath $<TARGET_FILE:mdi_bench>
        COMMENT "removing Nix RUNPATH from mdi_bench")
endif()
