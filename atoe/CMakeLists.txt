cmake_minimum_required(VERSION 3.20)
project(AtoePlain CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The same gbarecomp checkout the two game projects build against.
set(GBARECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../gbarecomp"
    CACHE PATH "Path to the gbarecomp framework checkout")
add_subdirectory("${GBARECOMP_ROOT}" gbarecomp-build)

# The USA build's generated code, as Knight of Lodis Recomp builds it.
set(ATOE_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../KnightOfLodisRecomp/generated")

file(GLOB ATOE_GENERATED_SHARDS CONFIGURE_DEPENDS
    "${ATOE_GENERATED_DIR}/recompiled_*.cpp")
set(ATOE_GENERATED_SOURCES
    ${ATOE_GENERATED_SHARDS}
    "${ATOE_GENERATED_DIR}/dispatch_table.cpp")
if(EXISTS "${ATOE_GENERATED_DIR}/symbol_map.cpp")
    list(APPEND ATOE_GENERATED_SOURCES
        "${ATOE_GENERATED_DIR}/symbol_map.cpp")
endif()

add_executable(AtoePlain src/main.cpp ${ATOE_GENERATED_SOURCES})
target_include_directories(AtoePlain PRIVATE
    "${ATOE_GENERATED_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_gbarecomp_runtime_stack(AtoePlain)
target_link_libraries(AtoePlain PRIVATE ${CMAKE_DL_LIBS})
