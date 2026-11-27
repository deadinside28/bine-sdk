# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
cmake_minimum_required(VERSION 3.16)
project(bine_plugin_upscaler_passthrough LANGUAGES C)

if(NOT TARGET bine::sdk)
    find_package(BineSdk CONFIG REQUIRED)
endif()

find_package(Vulkan QUIET)
if(TARGET Vulkan::Headers)
    set(_bine_vulkan_target Vulkan::Headers)
elseif(TARGET Vulkan::Vulkan)
    set(_bine_vulkan_target Vulkan::Vulkan)
else()
    find_path(VULKAN_INCLUDE_DIR vulkan/vulkan.h)
    if(NOT VULKAN_INCLUDE_DIR)
        message(FATAL_ERROR "Could not find vulkan/vulkan.h")
    endif()
endif()

add_library(bine_plugin_upscaler_passthrough SHARED plugin.c)
set_target_properties(bine_plugin_upscaler_passthrough PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden
)
target_link_libraries(bine_plugin_upscaler_passthrough PRIVATE bine::sdk)
if(_bine_vulkan_target)
    target_link_libraries(bine_plugin_upscaler_passthrough PRIVATE ${_bine_vulkan_target})
else()
    target_include_directories(bine_plugin_upscaler_passthrough PRIVATE "${VULKAN_INCLUDE_DIR}")
endif()
if(NOT MSVC)
    target_compile_options(bine_plugin_upscaler_passthrough PRIVATE -Wall -Wextra -Werror)
endif()
