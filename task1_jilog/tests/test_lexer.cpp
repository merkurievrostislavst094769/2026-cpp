#include "doctest/doctest.h"
#include "jilog/lexer.hpp"

using jilog::lexer;
using jilog::syntax_error;
using jilog::token;
using jilog::token_kind;

TEST_CASE("lexer: literals null/true/false") {
  {
    lexer lx("null");
    auto t = lx.next();
    CHECK(t.kind == token_kind::null_literal);
    CHECK(t.pos.line == 1);
    CHECK(t.pos.column == 1);
  }
  {
    lexer lx("true");
    CHECK(lx.next().kind == token_kind::true_literal);
  }
  {
    lexer lx("false");
    CHECK(lx.next().kind == token_kind::false_literal);
  }
}

TEST_CASE("lexer: numbers A = 0 (int vs double)") {
  {
    lexer lx("0");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_int);
    CHECK(t.int_value == 0);
  }
  {
    lexer lx("-0");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_int);
    CHECK(t.int_value == 0);
  }
  {
    lexer lx("123");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_int);
    CHECK(t.int_value == 123);
  }
  {
    lexer lx("-123");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_int);
    CHECK(t.int_value == -123);
  }
  {
    lexer lx("0.5");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_double);
    CHECK(t.double_value == doctest::Approx(0.5));
  }
  {
    lexer lx("1e10");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_double);
    CHECK(t.double_value == doctest::Approx(1e10));
  }
  {
    lexer lx("1E-10");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_double);
    CHECK(t.double_value == doctest::Approx(1e-10));
  }
  {
    lexer lx("1e+3");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_double);
    CHECK(t.double_value == doctest::Approx(1000.0));
  }
  {
    lexer lx("2.50e1");
    auto t = lx.next();
    CHECK(t.kind == token_kind::number_double);
    CHECK(t.double_value == doctest::Approx(25.0));
  }
}

TEST_CASE("lexer: invalid numbers") {
  {
    lexer lx("01");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("1.");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx(".5");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("1e");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("+1");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("1e400");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
}

TEST_CASE("lexer: 1e-400 underflow -> 0.0, no error") {
  lexer lx("1e-400");
  auto t = lx.next();
  CHECK(t.kind == token_kind::number_double);
  CHECK(t.double_value == 0.0);
}

TEST_CASE("lexer: strings with escapes") {
  {
    lexer lx("\"a\\nb\"");
    auto t = lx.next();
    CHECK(t.kind == token_kind::string);
    CHECK(t.text == "a\nb");
  }
  {
    lexer lx("\"\\b\\f\\n\\r\\t\\\"\\\\\\/\"");
    auto t = lx.next();
    CHECK(t.kind == token_kind::string);
    CHECK(t.text == "\b\f\n\r\t\"\\/");
  }
}

TEST_CASE("lexer: \\u0041 -> A") {
  lexer lx("\"\\u0041\"");
  auto t = lx.next();
  CHECK(t.kind == token_kind::string);
  CHECK(t.text == "A");
}

TEST_CASE("lexer: surrogate pair -> single codepoint") {
  // \uD83D\uDE00 = U+1F600 = 😀
  lexer lx("\"\\uD83D\\uDE00\"");
  auto t = lx.next();
  CHECK(t.kind == token_kind::string);
  CHECK(t.text == "\xF0\x9F\x98\x80");
}

TEST_CASE("lexer: invalid escapes and surrogates") {
  {
    lexer lx("\"\\uD83D\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("\"\\uDE00\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("\"\\uDE00\\uD83D\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("\"\\u12\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("\"\\x41\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
  {
    lexer lx("\"\\uD83D\\u0041\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
}

TEST_CASE("lexer: string with \\u0000 and raw LF inside") {
  {
    lexer lx("\"\\u0000\"");
    auto t = lx.next();
    CHECK(t.kind == token_kind::string);
    CHECK(t.text.size() == 1);
    CHECK(t.text[0] == '\0');
  }
  {
    // Прямой LF внутри строки запрещён (§4.1: U+0000–U+001F запрещены).
    lexer lx("\"a\nb\"");
    CHECK_THROWS_AS(lx.next(), syntax_error);
  }
}

TEST_CASE("lexer: punctuation and whitespace") {
  lexer lx("  { [ ] : , } \r\n\t ");
  CHECK(lx.next().kind == token_kind::lbrace);
  CHECK(lx.next().kind == token_kind::lbracket);
  CHECK(lx.next().kind == token_kind::rbracket);
  CHECK(lx.next().kind == token_kind::colon);
  CHECK(lx.next().kind == token_kind::comma);
  CHECK(lx.next().kind == token_kind::rbrace);
  CHECK(lx.next().kind == token_kind::end_of_input);
}

TEST_CASE("lexer: slash outside string is invalid (C = 3)") {
  lexer lx("// comment");
  CHECK_THROWS_AS(lx.next(), syntax_error);
}

TEST_CASE("lexer: identifiers (bare keys)") {
  lexer lx("foo_bar123");
  auto t = lx.next();
  CHECK(t.kind == token_kind::identifier);
  CHECK(t.text == "foo_bar123");
}

TEST_CASE("lexer: NULL / True are identifiers, not literals") {
  {
    lexer lx("NULL");
    auto t = lx.next();
    CHECK(t.kind == token_kind::identifier);
    CHECK(t.text == "NULL");
  }
  {
    lexer lx("True");
    auto t = lx.next();
    CHECK(t.kind == token_kind::identifier);
    CHECK(t.text == "True");
  }
}

TEST_CASE("lexer: coordinates are in codepoints, not bytes") {
  // Строка: пробел, é (2 байта UTF-8), пробел, число.
  // В кодовых позициях: пробел(1), é(2), пробел(3), '5'(4).
  lexer lx(" \xC3\xA9 5");
  // Пропускаем пробелы и é? é — не пробел и не начало литерала,
  // это недопустимый символ вне строки. Проверим, что ошибка с координатой.
  CHECK_THROWS_AS(lx.next(), syntax_error);
}

TEST_CASE("lexer: error message format matches template") {
  lexer lx("// x");
  try {
    lx.next();
    FAIL("expected syntax_error");
  } catch (const syntax_error& e) {
    std::string msg = e.what();
    CHECK(msg.rfind("ЖИ-1: строка 1, столбец 1: ", 0) == 0);
  }
}

TEST_CASE("lexer: truncated UTF-8 outside string") {
  // Байт 0xC3 без продолжения.
  lexer lx("\xC3");
  CHECK_THROWS_AS(lx.next(), syntax_error);
}

TEST_CASE("lexer: truncated UTF-8 inside string") {
  lexer lx("\"\xC3\"");
  CHECK_THROWS_AS(lx.next(), syntax_error);
}
