#include "doctest/doctest.h"
#include "jilog/parser.hpp"
#include "jilog/writer.hpp"

using jilog::node;
using jilog::reader;
using jilog::writer;

namespace {

std::string compact(std::string_view input) {
  reader r;
  writer w;
  return w.dump(r.parse(input));
}

std::string pretty(std::string_view input) {
  reader r;
  writer::options opts;
  opts.pretty = true;
  writer w(opts);
  return w.dump(r.parse(input));
}

}  // namespace

TEST_CASE("writer: golden g1 null") {
  CHECK(compact("null") == "null\n");
}

TEST_CASE("writer: golden g2 true") {
  CHECK(compact("true") == "true\n");
}

TEST_CASE("writer: golden g3 empty containers") {
  CHECK(compact("[]") == "[]\n");
  CHECK(compact("{}") == "{}\n");
}

TEST_CASE("writer: golden g4 nested") {
  std::string expected =
      "{\n"
      "  \"a\": [\n"
      "    1,\n"
      "    2\n"
      "  ],\n"
      "  \"b\": null\n"
      "}\n";
  CHECK(pretty("{\"a\":[1,2],\"b\":null}") == expected);
}

TEST_CASE("writer: golden g5 escape") {
  CHECK(compact("\"A\\n\\\\\"") == "\"A\\n\\\\\"\n");
}

TEST_CASE("writer: golden g6 slash not escaped") {
  CHECK(compact("\"\\/\"") == "\"/\"\n");
}

TEST_CASE("writer: golden g7 negative int") {
  CHECK(compact("-12") == "-12\n");
}

TEST_CASE("writer: A = 0 number forms") {
  CHECK(compact("25") == "25\n");
  CHECK(compact("25.0") == "25.0\n");
  CHECK(compact("2.5e1") == "25.0\n");
  CHECK(compact("-0") == "0\n");
  CHECK(compact("0.5") == "0.5\n");
}

TEST_CASE("writer: compact no spaces") {
  CHECK(compact("[1,2,3]") == "[1,2,3]\n");
  CHECK(compact("{\"a\":1,\"b\":2}") == "{\"a\":1,\"b\":2}\n");
}

TEST_CASE("writer: pretty indentation") {
  std::string expected =
      "[\n"
      "  1,\n"
      "  2\n"
      "]\n";
  CHECK(pretty("[1,2]") == expected);
}

TEST_CASE("writer: table order preserved") {
  CHECK(compact("{\"b\":1,\"a\":2}") == "{\"b\":1,\"a\":2}\n");
}

TEST_CASE("writer: round-trip") {
  const char* cases[] = {
      "null",
      "true",
      "false",
      "42",
      "3.14",
      "\"hello\"",
      "[]",
      "[1,2,3]",
      "{}",
      "{\"a\":1}",
      "{\"a\":[1,2],\"b\":null}",
      "[[1],[2]]",
      "{\"x\":{\"y\":1}}",
  };
  for (const char* c : cases) {
    reader r;
    node n = r.parse(c);
    writer w;
    std::string s = w.dump(n);
    node n2 = r.parse(s);
    CHECK(n == n2);
  }
}

TEST_CASE("writer: control doc 1 (KD-1)") {
  const char* input =
      "{\n"
      "  \"sensor\" : \"t-04\" ,\n"
      "  \"readings\" : [ 1 , 2.50e1 , -0 ] ,\n"
      "  \"meta\" : { \"unit\" : \"\\u00b0C\" , \"unit\" : \"\\u00b0K\" } ,\n"
      "  \"ok\" : true\n"
      "}";
  std::string expected =
      "{\n"
      "  \"sensor\": \"t-04\",\n"
      "  \"readings\": [\n"
      "    1,\n"
      "    25.0,\n"
      "    0\n"
      "  ],\n"
      "  \"meta\": {\n"
      "    \"unit\": \"°C\"\n"
      "  },\n"
      "  \"ok\": true\n"
      "}\n";
  CHECK(pretty(input) == expected);
}

TEST_CASE("writer: control doc 2 (KD-2) is error at parse") {
  const char* input =
      "[\n"
      "  1, 2, // три\n"
      "]";
  reader r;
  try {
    r.parse(input);
    FAIL("expected syntax_error");
  } catch (const jilog::syntax_error& e) {
    std::string msg = e.what();
    CHECK(msg.find("строка 2, столбец 9") != std::string::npos);
  }
}
