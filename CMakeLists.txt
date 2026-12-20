cmake_minimum_required(VERSION 3.25)

project(UltraViewerRemover
    VERSION 0.1.0
    DESCRIPTION "A modern Windows utility to audit UltraViewer"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SLINT_STYLE "fluent" CACHE STRING "Slint widget style")

include(FetchContent)

FetchContent_Declare(
    Slint
    GIT_REPOSITORY https://github.com/slint-ui/slint.git
    GIT_TAG release/1
    SOURCE_SUBDIR api/cpp
)

FetchContent_MakeAvailable(Slint)

find_package(Threads REQUIRED)
include(CTest)

add_executable(UltraViewerRemover
    src/main.cpp
    src/core/system-audit.cpp
    src/core/audit-history.cpp
    src/core/audit-collection.cpp
    src/core/system-diagnostics.cpp
    src/core/cleanup-preview.cpp
    src/core/cleanup-backup.cpp
    src/core/uninstaller.cpp
    src/core/force-cleanup.cpp
)

slint_target_sources(
    UltraViewerRemover
    src/ui/main-window.slint
)

target_include_directories(UltraViewerRemover
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_link_libraries(UltraViewerRemover
    PRIVATE
        Slint::Slint
        Threads::Threads
)

if(WIN32)
    target_compile_definitions(UltraViewerRemover PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
    )

    target_link_libraries(UltraViewerRemover
        PRIVATE
            advapi32
            shell32
            wintrust
            version
    )

    add_custom_command(
        TARGET UltraViewerRemover
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
            $<TARGET_RUNTIME_DLLS:UltraViewerRemover>
            $<TARGET_FILE_DIR:UltraViewerRemover>
        COMMAND_EXPAND_LISTS
    )
endif()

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

if(BUILD_TESTING)
    add_executable(UVR-CleanupPreview-Tests
        tests/cleanup-preview-tests.cpp
        src/core/cleanup-preview.cpp
    )

    target_include_directories(UVR-CleanupPreview-Tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
    )

    add_test(
        NAME cleanup-preview-safety
        COMMAND UVR-CleanupPreview-Tests
    )

    add_executable(UVR-AuditCollection-Tests
        tests/audit-collection-tests.cpp
        src/core/audit-collection.cpp
    )

    target_include_directories(UVR-AuditCollection-Tests
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/include
    )

    add_test(
        NAME audit-collection-capacity
        COMMAND UVR-AuditCollection-Tests
    )
endif()
