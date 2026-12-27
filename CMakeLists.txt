cmake_minimum_required(VERSION 3.16)
project(mini-vmm LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Mini VMM requires Linux. From the Mac, use ./scripts/remote-build.sh")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wpedantic)

add_library(kvm STATIC src/kvm.cpp)
target_include_directories(kvm PUBLIC include)
target_compile_features(kvm PUBLIC cxx_std_20)

add_executable(mini-vmm src/main.cpp)
target_link_libraries(mini-vmm PRIVATE kvm)
