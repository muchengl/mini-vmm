cmake_minimum_required(VERSION 3.16)
project(mini-vmm LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Mini VMM requires Linux. From the Mac, use ./scripts/remote-build.sh")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wpedantic)

add_library(kvm STATIC src/kvm.cpp src/io.cpp src/memory.cpp src/vm.cpp)
target_include_directories(kvm PUBLIC include)
target_compile_features(kvm PUBLIC cxx_std_20)

add_executable(mini-vmm src/main.cpp)
target_link_libraries(mini-vmm PRIVATE kvm)

include(CTest)
if(BUILD_TESTING)
    add_executable(io_test src/io_test.cpp)
    target_link_libraries(io_test PRIVATE kvm)
    add_test(NAME io COMMAND io_test)

    add_executable(memory_test src/memory_test.cpp)
    target_link_libraries(memory_test PRIVATE kvm)
    add_test(NAME memory COMMAND memory_test)
endif()
