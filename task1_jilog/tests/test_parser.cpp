#include "doctest/doctest.h"

#include "jilog/parser.hpp"

using jilog::node;
using jilog::reader;
using jilog::syntax_error;

TEST_CASE("parser: six node kinds on top level") {
  {
    reader r;
    node n = r.parse("null");
    CHECK(n.get_kind() == node::kind::blank);
  }
  {
    reader r;
    node n = r.parse("true");
    CHECK(n.get_kind() == node::kind::flag);
    CHECK(n.as_flag() == true);
  }
  {
    reader r;
    node n = r.parse("false");
    CHECK(n.get_kind() == node::kind::flag);
    CHECK(n.as_flag() == false);
  }
  {
    reader r;
    node n = r.parse("42");
    CHECK(n.get_kind() == node::kind::number);
    CHECK(n.as_int() == 42);
  }
  {
    reader r;
    node n = r.parse("3.14");
    CHECK(n.get_kind() == node::kind::number);
    CHECK(n.as_double() == doctest::Approx(3.14));
  }
  {
    reader r;
    node n = r.parse("\"hello\"");
    CHECK(n.get_kind() == node::kind::text);
    CHECK(n.as_text() == "hello");
  }
  {
    reader r;
    node n = r.parse("[1, 2, 3]");
    CHECK(n.get_kind() == node::kind::list);
    CHECK(n[0].as_int() == 1);
    CHECK(n[2].as_int() == 3);
  }
  {
    reader r;
    node n = r.parse("{\"a\": 1, \"b\": 2}");
    CHECK(n.get_kind() == node::kind::table);
    CHECK(n["a"].as_int() == 1);
    CHECK(n["b"].as_int() == 2);
  }
}

TEST_CASE("parser: empty list and table") {
  reader r;
  CHECK(r.parse("[]").get_kind() == node::kind::list);
  CHECK(r.parse("{}").get_kind() == node::kind::table);
}

TEST_CASE("parser: single-element list") {
  reader r;
  node n = r.parse("[42]");
  CHECK(n.get_kind() == node::kind::list);
  CHECK(n[0].as_int() == 42);
}

TEST_CASE("parser: bare keys (C = 3)") {
  reader r;
  node n = r.parse("{foo: 1, bar_baz: 2, _x: 3}");
  CHECK(n.get_kind() == node::kind::table);
  CHECK(n["foo"].as_int() == 1);
  CHECK(n["bar_baz"].as_int() == 2);
  CHECK(n["_x"].as_int() == 3);
}

TEST_CASE("parser: bare key NOT allowed as value") {
  reader r;
  CHECK_THROWS_AS(r.parse("{foo: bar}"), syntax_error);
}

TEST_CASE("parser: duplicate keys (B = 1, first wins)") {
  reader r;
  node n = r.parse("{\"a\": 1, \"a\": 2, \"b\": 3}");
  CHECK(n["a"].as_int() == 1);
  CHECK(n["b"].as_int() == 3);
}

TEST_CASE("parser: nested duplicate keys (B = 1)") {
  reader r;
  node n = r.parse("{\"a\": {\"x\": 1, \"x\": 2}}");
  CHECK(n["a"]["x"].as_int() == 1);
}

TEST_CASE("parser: trailing comma is error (C = 3)") {
  reader r;
  CHECK_THROWS_AS(r.parse("[1,]"), syntax_error);
  CHECK_THROWS_AS(r.parse("{\"a\": 1,}"), syntax_error);
}

TEST_CASE("parser: comments are error (C = 3)") {
  reader r;
  CHECK_THROWS_AS(r.parse("[1, 2, // comment\n]"), syntax_error);
}

TEST_CASE("parser: error coordinates and message format") {
  reader r;
  try {
    r.parse("{");
    FAIL("expected syntax_error");
  } catch (const syntax_error& e) {
    std::string msg = e.what();
    CHECK(msg.rfind("ЖИ-1: строка ", 0) == 0);
  }
}

TEST_CASE("parser: missing colon") {
  reader r;
  CHECK_THROWS_AS(r.parse("{\"a\" 1}"), syntax_error);
}

TEST_CASE("parser: trailing garbage") {
  reader r;
  CHECK_THROWS_AS(r.parse("null garbage"), syntax_error);
}

TEST_CASE("parser: whitespace and CR LF") {
  reader r;
  node n = r.parse("  \r\n [ 1 , 2 ] \r\n ");
  CHECK(n.get_kind() == node::kind::list);
  CHECK(n[0].as_int() == 1);
}

TEST_CASE("parser: max_depth exceeded") {
  reader::options opts;
  opts.max_depth = 3;
  reader r(opts);
  // Глубина 1: [ ... ]
  // Глубина 2: [ [ ... ] ]
  // Глубина 3: [ [ [ ... ] ] ]
  // Глубина 4: [ [ [ [ ... ] ] ] ] — превышение.
  CHECK_THROWS_AS(r.parse("[[[[1]]]]"), syntax_error);
  // Глубина 3 — ок.
  CHECK_NOTHROW(r.parse("[[[1]]]"));
}

TEST_CASE("parser: default max_depth is 128") {
  reader r;
  std::string s;
  for (int i = 0; i < 127; ++i) s.push_back('[');
  s.push_back('1');
  for (int i = 0; i < 127; ++i) s.push_back(']');
  // Глубина 127 <= 128 — ок.
  CHECK_NOTHROW(r.parse(s));
}
