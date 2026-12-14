cmake_minimum_required(VERSION 3.20)
project(AtojPlain CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# The same gbarecomp checkout the two game projects build against.
set(GBARECOMP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../../../gbarecomp"
    CACHE PATH "Path to the gbarecomp framework checkout")
add_subdirectory("${GBARECOMP_ROOT}" gbarecomp-build)

# The Japanese build's generated code, as Knight of Lodis Recomp builds it.
set(ATOJ_GENERATED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../../generated_atoj")
file(GLOB ATOJ_GENERATED_SHARDS CONFIGURE_DEPENDS
    "${ATOJ_GENERATED_DIR}/recompiled_*.cpp")
set(ATOJ_GENERATED_SOURCES
    ${ATOJ_GENERATED_SHARDS}
    "${ATOJ_GENERATED_DIR}/dispatch_table.cpp")
if(EXISTS "${ATOJ_GENERATED_DIR}/symbol_map.cpp")
    list(APPEND ATOJ_GENERATED_SOURCES
        "${ATOJ_GENERATED_DIR}/symbol_map.cpp")
endif()

# The Japanese game's code mods (KoL tools/build_code_mods.sh), so a patch
# that changes code plays here too, with the plain runtime.
file(GLOB ATOJ_CODE_MODS CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../generated_mods/japan/*.cpp")
add_executable(AtojPlain src/main.cpp ${ATOJ_GENERATED_SOURCES} ${ATOJ_CODE_MODS})
target_include_directories(AtojPlain PRIVATE
    "${ATOJ_GENERATED_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_gbarecomp_runtime_stack(AtojPlain)
target_link_libraries(AtojPlain PRIVATE ${CMAKE_DL_LIBS})
