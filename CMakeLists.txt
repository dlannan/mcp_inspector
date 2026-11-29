
cmake_minimum_required(VERSION 3.20)

project(mcp_inspector LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ---------------------------------------------------------
# External dependencies
# ---------------------------------------------------------

set(SOKOL_INCLUDE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/external/sokol"
    CACHE PATH "Directory containing sokol_app.h and sokol_gfx.h")

set(SOKOL_NUKLEAR_INCLUDE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/external/sokol_nuklear"
    CACHE PATH "Directory containing sokol_nuklear.h")

# MCP Library
set(MCP_LIBRARY_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/external/cpp-mcp/lib"
    CACHE PATH "Directory containing mcp_library.dll and mcp_library.lib")

set(MCP_LIBRARY_INCLUDE_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/external/cpp-mcp/library"
    CACHE PATH "Directory containing mcp_library.h")

set(MCP_LIBRARY_IMPLIB
    "${MCP_LIBRARY_DIR}/mcp_library.lib"
    CACHE FILEPATH "MCP library import library")

set(MCP_LIBRARY_DLL
    "${MCP_LIBRARY_DIR}/mcp_library.dll"
    CACHE FILEPATH "MCP library runtime DLL")


# ---------------------------------------------------------
# Validate dependencies
# ---------------------------------------------------------

if(NOT EXISTS "${MCP_LIBRARY_IMPLIB}")
    message(FATAL_ERROR
        "MCP import library not found: ${MCP_LIBRARY_IMPLIB}")
endif()

if(NOT EXISTS "${MCP_LIBRARY_DLL}")
    message(FATAL_ERROR
        "MCP DLL not found: ${MCP_LIBRARY_DLL}")
endif()

if(NOT EXISTS "${MCP_LIBRARY_INCLUDE_DIR}/mcp_library.h")
    message(FATAL_ERROR
        "MCP header not found: ${MCP_LIBRARY_INCLUDE_DIR}/mcp_library.h")
endif()


# ---------------------------------------------------------
# Application
# ---------------------------------------------------------

add_executable(mcp_inspector
    src/app.c
    src/ui/ui.c
)

target_include_directories(mcp_inspector PRIVATE
    "${SOKOL_INCLUDE_DIR}"
    "${SOKOL_NUKLEAR_INCLUDE_DIR}"
    "${MCP_LIBRARY_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(mcp_inspector PRIVATE
    "${MCP_LIBRARY_IMPLIB}"
)


# ---------------------------------------------------------
# Platform configuration
# ---------------------------------------------------------

if(WIN32)

    target_compile_definitions(mcp_inspector PRIVATE
        SOKOL_WIN32
        SOKOL_D3D11
        _CRT_SECURE_NO_WARNINGS
    )

    target_link_libraries(mcp_inspector PRIVATE
        user32
        gdi32
        shell32
    )

    # Copy MCP DLL beside the executable.
    add_custom_target(copy_mcp_dll ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${MCP_LIBRARY_DLL}"
            "$<TARGET_FILE_DIR:mcp_inspector>/mcp_library.dll"
        DEPENDS mcp_inspector
        VERBATIM
    )

elseif(APPLE)

    target_compile_definitions(mcp_inspector PRIVATE
        SOKOL_METAL
    )

    target_link_libraries(mcp_inspector PRIVATE
        "-framework Cocoa"
        "-framework QuartzCore"
        "-framework Metal"
        "-framework MetalKit"
        "-framework IOKit"
    )

else()

    target_compile_definitions(mcp_inspector PRIVATE
        SOKOL_GLCORE
    )

    find_package(X11 REQUIRED)

    target_link_libraries(mcp_inspector PRIVATE
        X11
        Xi
        Xcursor
        GL
        dl
        pthread
    )

endif()
