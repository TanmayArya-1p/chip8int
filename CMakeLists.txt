cmake_minimum_required(VERSION 3.11)
project(chip8int)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)
FetchContent_Declare(
    asmjit
    GIT_REPOSITORY https://github.com/asmjit/asmjit.git
    GIT_TAG        master
)
set(ASMJIT_STATIC ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(asmjit)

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
target_link_libraries(chip8 PRIVATE asmjit::asmjit)
