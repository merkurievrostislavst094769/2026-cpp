add_library(lablog STATIC
  src/fletcher.cpp
)
target_include_directories(lablog PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
apply_sanitizers(lablog)

add_executable(lablog_tests
  tests/test_fletcher.cpp
)
target_link_libraries(lablog_tests PRIVATE lablog)
target_include_directories(lablog_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../third_party
)
apply_sanitizers(lablog_tests)

add_test(NAME lablog_tests COMMAND lablog_tests)
