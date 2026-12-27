cmake_minimum_required(VERSION 3.16)
project(mini-vmm LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Mini VMM requires Linux. From the Mac, use ./scripts/remote-build.sh")
endif()

add_executable(mini-vmm src/main.cpp)
target_compile_features(mini-vmm PRIVATE cxx_std_20)
set_target_properties(mini-vmm PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(mini-vmm PRIVATE -Wall -Wextra -Wpedantic)
