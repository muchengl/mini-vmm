cmake_minimum_required(VERSION 3.16)
project(mini-vmm LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "Mini VMM requires Linux. From the Mac, use ./scripts/remote-build.sh")
endif()

set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-Wall -Wextra -Wpedantic)

# The linker resolves the guest's message address using the same base as the loader.
set(RAW_LOAD_ADDRESS 0x1000)
foreach(guest IN ITEMS hello echo)
    add_custom_command(
        OUTPUT ${guest}.bin
        BYPRODUCTS ${guest}.o
        COMMAND as --32 -o ${guest}.o ${CMAKE_CURRENT_SOURCE_DIR}/src/${guest}.asm
        COMMAND ${CMAKE_LINKER} -m elf_i386 --oformat binary -Ttext ${RAW_LOAD_ADDRESS}
                -o ${guest}.bin ${guest}.o
        DEPENDS src/${guest}.asm
        VERBATIM
    )
    add_custom_target(${guest} DEPENDS ${guest}.bin)
endforeach()

add_library(kvm STATIC src/kvm.cpp src/io.cpp src/serial.cpp src/memory.cpp
                       src/vm.cpp src/loader.cpp src/linux_loader.cpp src/linux_boot.cpp src/vcpu.cpp)
target_include_directories(kvm PUBLIC include)
target_compile_features(kvm PUBLIC cxx_std_20)

add_executable(mini-vmm src/main.cpp)
add_dependencies(mini-vmm hello echo)
target_compile_definitions(mini-vmm PRIVATE RAW_LOAD_ADDRESS=${RAW_LOAD_ADDRESS})
target_link_libraries(mini-vmm PRIVATE kvm)

include(CTest)
if(BUILD_TESTING)
    add_executable(io_test src/io_test.cpp)
    target_link_libraries(io_test PRIVATE kvm)
    add_test(NAME io COMMAND io_test)
    set_tests_properties(io PROPERTIES TIMEOUT 5)

    add_executable(memory_test src/memory_test.cpp)
    target_link_libraries(memory_test PRIVATE kvm)
    add_test(NAME memory COMMAND memory_test)

    add_executable(loader_test src/loader_test.cpp)
    add_dependencies(loader_test hello)
    target_compile_definitions(loader_test PRIVATE RAW_LOAD_ADDRESS=${RAW_LOAD_ADDRESS})
    target_link_libraries(loader_test PRIVATE kvm)
    add_test(NAME loader COMMAND loader_test hello.bin)
    add_test(NAME loader_kvm COMMAND loader_test hello.bin --kvm)
    set_tests_properties(loader_kvm PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(linux_loader_test src/linux_loader_test.cpp)
    target_link_libraries(linux_loader_test PRIVATE kvm)
    add_test(NAME linux_loader COMMAND linux_loader_test)
    set(TEST_KERNEL "${CMAKE_CURRENT_SOURCE_DIR}/images/openwrt-24.10.2-x86-64/bzImage")
    add_test(NAME linux_image COMMAND linux_loader_test "${TEST_KERNEL}")
    add_test(NAME linux_image_kvm COMMAND linux_loader_test "${TEST_KERNEL}" --kvm)
    set_tests_properties(linux_image linux_image_kvm PROPERTIES SKIP_RETURN_CODE 77)

    add_executable(vcpu_test src/vcpu_test.cpp)
    add_dependencies(vcpu_test hello)
    target_compile_definitions(vcpu_test PRIVATE RAW_LOAD_ADDRESS=${RAW_LOAD_ADDRESS})
    target_link_libraries(vcpu_test PRIVATE kvm)
    add_test(NAME vcpu_kvm COMMAND vcpu_test hello.bin)
    add_test(NAME echo_kvm COMMAND bash ${CMAKE_CURRENT_SOURCE_DIR}/scripts/echo-test.sh
             $<TARGET_FILE:mini-vmm> echo.bin)
    set_tests_properties(vcpu_kvm echo_kvm PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 10)
endif()
