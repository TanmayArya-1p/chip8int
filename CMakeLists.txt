cmake_minimum_required(VERSION 3.14)
project(chip8int)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(LLVM REQUIRED CONFIG
    PATHS /usr/lib/llvm-18/lib/cmake/llvm
    NO_DEFAULT_PATH)

message(STATUS "Found LLVM ${LLVM_PACKAGE_VERSION}")
message(STATUS "LLVM include dirs : ${LLVM_INCLUDE_DIRS}")
message(STATUS "LLVM library dirs : ${LLVM_LIBRARY_DIRS}")

llvm_map_components_to_libnames(llvm_libs
    support
    core
    irreader
    orcjit
    nativecodegen
    x86codegen
    x86asmparser
    x86desc
    x86info
)

add_executable(chip8
    src/main.cc
    src/memory.cc
    src/interpreter.cc
    src/jit.cc
)

target_compile_options(chip8 PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

find_package(SDL2 REQUIRED)
target_include_directories(chip8 PRIVATE ${SDL2_INCLUDE_DIRS})
target_link_libraries(chip8 PRIVATE ${SDL2_LIBRARIES})

target_include_directories(chip8 PRIVATE ${CMAKE_SOURCE_DIR}/include)

target_include_directories(chip8 PRIVATE ${LLVM_INCLUDE_DIRS})
target_compile_definitions(chip8 PRIVATE ${LLVM_DEFINITIONS})
target_link_libraries(chip8 PRIVATE ${llvm_libs})
