cmake_minimum_required(VERSION 3.20)
project(AtojPlain CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The same gbarecomp checkout the two game projects build against.
set(GBARECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../gbarecomp"
    CACHE PATH "Path to the gbarecomp framework checkout")
add_subdirectory("${GBARECOMP_ROOT}" gbarecomp-build)

file(GLOB ATOJ_GENERATED_SHARDS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/generated/recompiled_*.cpp")
set(ATOJ_GENERATED_SOURCES
    ${ATOJ_GENERATED_SHARDS}
    "${CMAKE_CURRENT_SOURCE_DIR}/generated/dispatch_table.cpp")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/symbol_map.cpp")
    list(APPEND ATOJ_GENERATED_SOURCES
        "${CMAKE_CURRENT_SOURCE_DIR}/generated/symbol_map.cpp")
endif()

add_executable(AtojPlain src/main.cpp ${ATOJ_GENERATED_SOURCES})
target_include_directories(AtojPlain PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/generated"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_gbarecomp_runtime_stack(AtojPlain)
target_link_libraries(AtojPlain PRIVATE ${CMAKE_DL_LIBS})
