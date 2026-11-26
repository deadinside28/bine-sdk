# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
cmake_minimum_required(VERSION 3.16)
project(bine_plugin_upscaler_passthrough LANGUAGES C)

if(NOT TARGET bine::sdk)
    find_package(BineSdk REQUIRED)
endif()

add_library(bine_plugin_upscaler_passthrough SHARED plugin.c)
set_target_properties(bine_plugin_upscaler_passthrough PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden
)
target_link_libraries(bine_plugin_upscaler_passthrough PRIVATE bine::sdk)
target_compile_options(bine_plugin_upscaler_passthrough PRIVATE -Wall -Wextra -Werror)
