cmake_minimum_required(VERSION 3.16)
project(semester CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_SANITIZERS "Enable ASan+UBSan" OFF)
option(ENABLE_TSAN "Enable TSan" OFF)

include(cmake/Sanitizers.cmake)

enable_testing()

add_subdirectory(task1_jilog)
add_subdirectory(task2_lablog)
add_subdirectory(task3_wavebench)
