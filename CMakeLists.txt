
cmake_minimum_required(VERSION 3.25)

project(UltraViewerRemover
    VERSION 0.1.0
    DESCRIPTION "A modern Windows utility to audit and remove UltraViewer"
    LANGUAGES CXX
)

# C++26
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Application
add_executable(UltraViewerRemover
    src/main.cpp
)

# Include directories
target_include_directories(UltraViewerRemover
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# Compiler options
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(UltraViewerRemover PRIVATE
        -Wall
        -Wextra
        -Wpedantic
    )
elseif(MSVC)
    target_compile_options(UltraViewerRemover PRIVATE
        /W4
        /permissive-
    )
endif()

# Windows configuration
if(WIN32)
    target_compile_definitions(UltraViewerRemover PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
    )
endif()
