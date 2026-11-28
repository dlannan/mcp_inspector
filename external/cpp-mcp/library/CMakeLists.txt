cmake_minimum_required(VERSION 3.10)

include_directories(${CMAKE_CURRENT_SOURCE_DIR})

# MCP Library C DLL
add_library(mcp_library SHARED mcp_library.cpp )

target_link_libraries(mcp_library PRIVATE mcp)

target_include_directories(mcp_library PRIVATE
    ${CMAKE_SOURCE_DIR}/include
)

if(OPENSSL_FOUND)
    target_link_libraries(mcp_library PRIVATE ${OPENSSL_LIBRARIES})
endif()
