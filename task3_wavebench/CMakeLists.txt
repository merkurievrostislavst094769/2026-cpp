add_library(wavebench STATIC
  src/bench.cpp
)
target_include_directories(wavebench PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
apply_sanitizers(wavebench)

add_executable(wavebench_tests
  tests/test_bench.cpp
)
target_link_libraries(wavebench_tests PRIVATE wavebench)
target_include_directories(wavebench_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../third_party
)
apply_sanitizers(wavebench_tests)

add_test(NAME wavebench_tests COMMAND wavebench_tests)
