cmake_minimum_required(VERSION 3.20)
project(mcp_inspector LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Supply these paths when configuring, or adjust them for your local layout.
set(SOKOL_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/sokol" CACHE PATH "Directory containing sokol_app.h and sokol_gfx.h")
set(SOKOL_NUKLEAR_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/sokol_nuklear" CACHE PATH "Directory containing sokol_nuklear.h")
set(CPP_MCP_INCLUDE_DIR "" CACHE PATH "cpp-mcp public include directory")
set(CPP_MCP_LIBRARY "" CACHE FILEPATH "Built cpp-mcp library")

add_executable(mcp_inspector
    src/app.c
    src/ui/ui.c
)

target_include_directories(mcp_inspector PRIVATE
    "${SOKOL_INCLUDE_DIR}"
    "${SOKOL_NUKLEAR_INCLUDE_DIR}"
    "${CPP_MCP_INCLUDE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

if(CPP_MCP_LIBRARY)
    target_link_libraries(mcp_inspector PRIVATE "${CPP_MCP_LIBRARY}")
endif()

if(WIN32)
    target_compile_definitions(mcp_inspector PRIVATE
        SOKOL_WIN32
        SOKOL_D3D11
        _CRT_SECURE_NO_WARNINGS
    )
    target_link_libraries(mcp_inspector PRIVATE user32 gdi32 shell32)
elseif(APPLE)
    target_compile_definitions(mcp_inspector PRIVATE SOKOL_METAL)
    target_link_libraries(mcp_inspector PRIVATE
        "-framework Cocoa"
        "-framework QuartzCore"
        "-framework Metal"
        "-framework MetalKit"
        "-framework IOKit"
    )
else()
    target_compile_definitions(mcp_inspector PRIVATE SOKOL_GLCORE)
    find_package(X11 REQUIRED)
    target_link_libraries(mcp_inspector PRIVATE X11 Xi Xcursor GL dl pthread)
endif()
