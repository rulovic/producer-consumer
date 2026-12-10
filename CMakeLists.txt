cmake_minimum_required(VERSION 3.17)

project(ProducerConsumerExamples LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Properly find and link pthreads across Linux/macOS/Windows
find_package(Threads REQUIRED)

# Optional sanitizer configuration: OFF | tsan | asan
set(SANITIZER "OFF" CACHE STRING "Enable sanitizers: OFF, tsan, asan")

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    if(SANITIZER STREQUAL "tsan")
        message(STATUS "Building with ThreadSanitizer (TSan)")
        add_compile_options(-fsanitize=thread -g -O1 -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread)
    elseif(SANITIZER STREQUAL "asan")
        message(STATUS "Building with AddressSanitizer + UBSan")
        add_compile_options(-fsanitize=address,undefined -g -O1 -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    elseif(NOT SANITIZER STREQUAL "OFF")
        message(FATAL_ERROR "Unknown SANITIZER option: ${SANITIZER}. Use OFF, tsan, or asan.")
    endif()
endif()

add_executable(condition_variable examples/condition_variable/main.cpp)
target_link_libraries(condition_variable PRIVATE Threads::Threads)

add_executable(bounded_buffer examples/bounded_buffer/main.cpp)
target_link_libraries(bounded_buffer PRIVATE Threads::Threads)

add_executable(buffer_with_shutdown examples/buffer_with_shutdown/main.cpp)
target_link_libraries(buffer_with_shutdown PRIVATE Threads::Threads)

enable_testing()
add_test(
    NAME AutomatedSigintShutdown
    COMMAND zsh ${CMAKE_SOURCE_DIR}/tests/test_shutdown.zsh $<TARGET_FILE:buffer_with_shutdown>
)
