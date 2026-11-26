# SPDX-FileCopyrightText: Copyright 2026 bine contributors
# SPDX-License-Identifier: 0BSD
cmake_minimum_required(VERSION 3.16)
project(bine_example_frontend_null VERSION 0.1.0 LANGUAGES C)

add_library(bine_frontend_null SHARED frontend_null.c)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../include/bine/frontend.h")
    target_include_directories(bine_frontend_null PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../include")
elseif(TARGET bine::sdk)
    target_link_libraries(bine_frontend_null PRIVATE bine::sdk)
else()
    find_package(BineSdk REQUIRED)
    target_link_libraries(bine_frontend_null PRIVATE bine::sdk)
endif()

set_target_properties(bine_frontend_null PROPERTIES
    C_STANDARD 99
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
    C_VISIBILITY_PRESET hidden
)
if(NOT MSVC)
    target_compile_options(bine_frontend_null PRIVATE -pedantic -Wall -Wextra -Werror)
endif()
