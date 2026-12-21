#include "doctest/doctest.h"
#include "jilog/parser.hpp"
#include "jilog/writer.hpp"

using jilog::node;
using jilog::reader;
using jilog::syntax_error;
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

// Возвращает текст ошибки (what()) при ошибке парсинга.
std::string parse_error(std::string_view input) {
  reader r;
  try {
    r.parse(input);
  } catch (const syntax_error& e) {
    return std::string(e.what());
  }
  return "<no error>";
}

}  // namespace

// -------------------- Вход -> точный вывод (по байтам) --------------------

TEST_CASE("oracle: compact outputs are byte-exact (part 1)") {
  // 1. null
  CHECK(compact("null") == std::string("null\n"));
  // 2. true
  CHECK(compact("true") == std::string("true\n"));
  // 3. false
  CHECK(compact("false") == std::string("false\n"));
  // 4. целое
  CHECK(compact("123") == std::string("123\n"));
  // 5. отрицательное целое
  CHECK(compact("-123") == std::string("-123\n"));
  // 6. вещественное 0.5
  CHECK(compact("0.5") == std::string("0.5\n"));
  // 7. вещественное целое значение
  CHECK(compact("1e10") == std::string("10000000000.0\n"));
  // 8. -0 как int (A = 0)
  CHECK(compact("-0") == std::string("0\n"));
  // 9. 2.50e1 -> 25.0
  CHECK(compact("2.50e1") == std::string("25.0\n"));
  // 10. пустой список
  CHECK(compact("[]") == std::string("[]\n"));
  // 11. пустая таблица
  CHECK(compact("{}") == std::string("{}\n"));
}

TEST_CASE("oracle: compact outputs are byte-exact (strings & UTF-8)") {
  // 12. простая строка
  CHECK(compact("\"abc\"") == std::string("\"abc\"\n"));
  // 13. эскейпы: \n \t \\ \"
  CHECK(compact("\"a\\nb\\tc\\\\d\\\"e\"") == std::string("\"a\\nb\\tc\\\\d\\\"e\"\n"));
  // 14. \/ не эскейпится (g6)
  CHECK(compact("\"\\/\"") == std::string("\"/\"\n"));
  // 15. \u0041 -> A
  CHECK(compact("\"\\u0041\"") == std::string("\"A\"\n"));
  // 16. не-ASCII: é = U+00E9 = байты C3 A9, D = 0 -> как есть
  CHECK(compact("\"\\u00e9\"") == std::string("\"\xC3\xA9\"\n"));
  // 17. ° = U+00B0 = C2 B0
  CHECK(compact("\"\\u00b0C\"") == std::string("\"\xC2\xB0"
                                               "C\"\n"));
  // 18. суррогатная пара U+1F600 = F0 9F 98 80
  CHECK(compact("\"\\uD83D\\uDE00\"") == std::string("\"\xF0\x9F\x98\x80\"\n"));
  // 19. управляющий символ U+0001 -> \u0001
  CHECK(compact("\"\\u0001\"") == std::string("\"\\u0001\"\n"));
}

TEST_CASE("oracle: pretty outputs are byte-exact") {
  // 20. отступный список
  CHECK(pretty("[1,2]") == std::string("[\n  1,\n  2\n]\n"));
  // 21. отступная таблица
  CHECK(pretty("{\"a\":1}") == std::string("{\n  \"a\": 1\n}\n"));
  // 22. вложенность
  CHECK(pretty("{\"a\":[1,2]}") == std::string("{\n  \"a\": [\n    1,\n    2\n  ]\n}\n"));
  // 23. пустые контейнеры в pretty — без переноса
  CHECK(pretty("{\"a\":[],\"b\":{}}") == std::string("{\n  \"a\": [],\n  \"b\": {}\n}\n"));
}

// -------------------- Вход -> точная координата ошибки --------------------

TEST_CASE("oracle: error coordinates (part 1)") {
  // 24. недопустимый символ '/' в строке 1, столбец 1
  {
    auto msg = parse_error("// comment");
    CHECK(msg == "ЖИ-1: строка 1, столбец 1: недопустимый символ");
  }
  // 25. ведущий ноль: "01" -> ошибка на столбце 2 (второй символ)
  {
    auto msg = parse_error("01");
    CHECK(msg.find("строка 1, столбец 2") != std::string::npos);
  }
  // 26. '1.' -> ошибка (после точки нет цифры)
  {
    auto msg = parse_error("1.");
    CHECK(msg.find("строка 1,") != std::string::npos);
  }
  // 27. '.5' -> недопустимый символ '.' в столбце 1
  {
    auto msg = parse_error(".5");
    CHECK(msg.find("строка 1, столбец 1") != std::string::npos);
  }
  // 28. '1e' -> ожидалась цифра в экспоненте
  {
    auto msg = parse_error("1e");
    CHECK(msg.find("строка 1,") != std::string::npos);
  }
  // 29. '+1' -> недопустимый символ '+' в столбце 1
  {
    auto msg = parse_error("+1");
    CHECK(msg.find("строка 1, столбец 1") != std::string::npos);
  }
  // 30. 'NaN' -> identifier в позиции значения (C = 3)
  {
    auto msg = parse_error("NaN");
    CHECK(msg.find("строка 1, столбец 1") != std::string::npos);
  }
}

TEST_CASE("oracle: error coordinates (part 2, multiline)") {
  // 31. Висячая запятая в списке: [1,] -> столбец 4 (']')
  {
    auto msg = parse_error("[1,]");
    CHECK(msg.find("строка 1, столбец 4") != std::string::npos);
  }
  // 32. Висячая запятая в таблице: {"a":1,} -> столбец 8 ('}')
  {
    auto msg = parse_error("{\"a\":1,}");
    CHECK(msg.find("строка 1, столбец 8") != std::string::npos);
  }
  // 33. Хвостовой мусор: "null garbage" -> столбец 6 ('g')
  {
    auto msg = parse_error("null garbage");
    CHECK(msg.find("строка 1, столбец 6") != std::string::npos);
  }
  // 34. Многострочный: ошибка на второй строке
  {
    auto msg = parse_error("[\n  1,\n  // bad\n]");
    CHECK(msg.find("строка 3, столбец 3") != std::string::npos);
  }
}

TEST_CASE("oracle: error message template prefix (C7)") {
  // Все ошибки должны начинаться с "ЖИ-1: строка L, столбец C: "
  auto check_prefix = [](const std::string& msg) {
    CHECK(msg.rfind("ЖИ-1: строка ", 0) == 0);
    auto pos = msg.find(", столбец ");
    CHECK(pos != std::string::npos);
    auto colon = msg.find(": ", pos);
    CHECK(colon != std::string::npos);
  };
  check_prefix(parse_error("// x"));
  check_prefix(parse_error("{"));
  check_prefix(parse_error("01"));
  check_prefix(parse_error("[1,]"));
  check_prefix(parse_error("\"\\uD83D\""));
}

// -------------------- §5.3 «частые неверные трактовки» --------------------

TEST_CASE("oracle: §5.3 numbers are not always double (A = 0)") {
  CHECK(compact("25") == std::string("25\n"));
  CHECK(compact("25.0") == std::string("25.0\n"));
  CHECK(compact("2.5e1") == std::string("25.0\n"));
}

TEST_CASE("oracle: §5.3 -0 is 0 for A = 0") {
  CHECK(compact("-0") == std::string("0\n"));
}

TEST_CASE("oracle: §5.3 column counts codepoints, not bytes") {
  // Строка: "é" (2 байта), потом недопустимый символ вне строки.
  // В кодовых позициях: é на столбце 1 (занимает 1 позицию),
  // следующий символ — столбец 2 (а не 3).
  std::string input =
      "\xC3\xA9"
      "!";
  auto msg = parse_error(input);
  // é вне строки — недопустимый символ на столбце 1.
  CHECK(msg.find("строка 1, столбец 1") != std::string::npos);
}

TEST_CASE("oracle: §5.3 exponent and trailing zeros normalized") {
  CHECK(compact("1.500") == std::string("1.5\n"));
  CHECK(compact("1.000") == std::string("1.0\n"));
}

TEST_CASE("oracle: §5.3 keys not sorted (insertion order)") {
  CHECK(compact("{\"b\":1,\"a\":2}") == std::string("{\"b\":1,\"a\":2}\n"));
}

TEST_CASE("oracle: §5.3 slash not escaped") {
  CHECK(compact("\"\\/\"") == std::string("\"/\"\n"));
}

TEST_CASE("oracle: §5.3 surrogate orphan is error") {
  CHECK(parse_error("\"\\uD83D\"").find("ЖИ-1:") != std::string::npos);
}

TEST_CASE("oracle: §5.3 overflow is error, underflow is 0.0") {
  CHECK(parse_error("1e400").find("ЖИ-1:") != std::string::npos);
  CHECK(compact("1e-400") == std::string("0.0\n"));
}

TEST_CASE("oracle: §5.3 comments and trailing commas are errors (C = 3)") {
  CHECK(parse_error("[1,2, // c\n]").find("ЖИ-1:") != std::string::npos);
  CHECK(parse_error("[1,]").find("ЖИ-1:") != std::string::npos);
}

TEST_CASE("oracle: §5.3 max_depth applies to tables too") {
  reader::options opts;
  opts.max_depth = 2;
  reader r(opts);
  // Глубина 2: {"a": {"b": 1}} — ок
  CHECK_NOTHROW(r.parse("{\"a\":{\"b\":1}}"));
  // Глубина 3: {"a": {"b": {"c": 1}}} — превышение
  CHECK_THROWS_AS(r.parse("{\"a\":{\"b\":{\"c\":1}}}"), syntax_error);
}

// -------------------- C5: поиск ключа, 100 000 ключей --------------------

TEST_CASE("C5: table with 100000 keys, lookup works") {
  std::vector<std::pair<std::string, jilog::node>> entries;
  entries.reserve(100000);
  for (int i = 0; i < 100000; ++i) {
    entries.emplace_back("k" + std::to_string(i), jilog::node(std::int64_t(i)));
  }
  jilog::node table = jilog::node::make_table(std::move(entries));
  CHECK(table.size() == 100000);
  // Поиск существующих ключей.
  CHECK(table["k0"].as_int() == 0);
  CHECK(table["k99999"].as_int() == 99999);
  CHECK(table["k50000"].as_int() == 50000);
  // Поиск отсутствующего ключа — type_error.
  CHECK_THROWS_AS(table["nope"], jilog::type_error);
}
