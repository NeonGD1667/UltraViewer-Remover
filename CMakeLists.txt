
cmake_minimum_required(VERSION 3.25)

project(UltraViewerRemover
    VERSION 0.1.0
    DESCRIPTION "A modern Windows utility to audit and safely remove UltraViewer"
    LANGUAGES C CXX
)

# C++26
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Slint configuration
set(SLINT_STYLE "fluent" CACHE STRING "Slint widget style")

include(FetchContent)

FetchContent_Declare(
    Slint
    GIT_REPOSITORY https://github.com/slint-ui/slint.git
    GIT_TAG release/1
    SOURCE_SUBDIR api/cpp
)

FetchContent_MakeAvailable(Slint)

# Application
add_executable(UltraViewerRemover
    src/main.cpp
)

# Slint UI sources
slint_target_sources(
    UltraViewerRemover
    src/ui/main-window.slint
)

# Include directories
target_include_directories(UltraViewerRemover
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

# Link Slint
target_link_libraries(UltraViewerRemover
    PRIVATE
        Slint::Slint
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

# Windows definitions
if(WIN32)
    target_compile_definitions(UltraViewerRemover PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
    )

    # Copy runtime DLLs next to executable
    add_custom_command(
        TARGET UltraViewerRemover
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
            $<TARGET_RUNTIME_DLLS:UltraViewerRemover>
            $<TARGET_FILE_DIR:UltraViewerRemover>
        COMMAND_EXPAND_LISTS
    )
endif()
