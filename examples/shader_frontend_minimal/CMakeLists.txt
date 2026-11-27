# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
cmake_minimum_required(VERSION 3.16)
project(bine_shader_frontend_minimal VERSION 0.1.0 LANGUAGES C)

if(NOT TARGET bine::sdk)
    find_package(BineSdk CONFIG REQUIRED)
endif()

add_library(bine_shader_frontend_minimal SHARED shader_frontend_minimal.c)
set_target_properties(bine_shader_frontend_minimal PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden
)
target_link_libraries(bine_shader_frontend_minimal PRIVATE bine::sdk)
if(NOT MSVC)
    target_compile_options(bine_shader_frontend_minimal PRIVATE -pedantic -Wall -Wextra -Werror)
endif()
