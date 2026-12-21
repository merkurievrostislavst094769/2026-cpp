add_library(jilog STATIC
  src/node.cpp
  src/lexer.cpp
  src/parser.cpp
  src/writer.cpp
)
target_include_directories(jilog PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
apply_sanitizers(jilog)

add_executable(unit_tests
  tests/test_node.cpp
  tests/test_lexer.cpp
  tests/test_parser.cpp
  tests/test_writer.cpp
  tests/test_oracle.cpp
  tests/test_fuzzer.cpp
)
target_link_libraries(unit_tests PRIVATE jilog)
target_include_directories(unit_tests PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/../third_party
)
apply_sanitizers(unit_tests)

add_test(NAME unit_tests COMMAND unit_tests)
