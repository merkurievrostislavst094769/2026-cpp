#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <variant>

#include "jilog/node.hpp"

namespace jilog {

enum class token_kind {
  null_literal,
  true_literal,
  false_literal,
  number_int,
  number_double,
  string,
  identifier,
  lbrace,
  rbrace,
  lbracket,
  rbracket,
  colon,
  comma,
  end_of_input,
};

struct token {
  token_kind kind = token_kind::end_of_input;
  position pos{};
  std::string text;       // для string и identifier
  std::int64_t int_value = 0;
  double double_value = 0.0;
};

class lexer {
 public:
  explicit lexer(std::string_view text);

  token next();

 private:
  std::string_view text_;
  std::size_t pos_ = 0;       // байтовый индекс в text_
  std::size_t line_ = 1;
  std::size_t column_ = 1;

  // Пропуск пробельных знаков (U+0020, \t, \r, \n). Обновляет line_/column_.
  void skip_whitespace();

  // Текущий байт (0, если конец).
  unsigned char peek() const;
  // Текущий байт + смещение (для lookahead), 0 если за концом.
  unsigned char peek_at(std::size_t offset) const;

  // Продвинуть на один байт, обновляя позицию.
  // Возвращает true, если был переход на новую строку (LF).
  bool advance_byte();

  // Прочитать следующий код-поинт UTF-8. Бросает syntax_error при
  // невалидной последовательности. Возвращает код-поинт и продвигает
  // позицию на соответствующее число байт.
  char32_t read_utf8_codepoint();

  // Ошибка с координатой текущей позиции.
  [[noreturn]] void fail(const std::string& reason) const;

  // Разбор строки (после открывающей кавычки).
  token read_string(position start);

  // Разбор числа (начиная с текущей позиции).
  token read_number(position start);

  // Разбор идентификатора (bare key) [A-Za-z_][A-Za-z0-9_]*.
  token read_identifier(position start);

  // Разбор литерала null/true/false. Возвращает true, если распознан.
  bool try_read_literal(const char* lit, token_kind kind, position start,
                        token& out);
};

}  // namespace jilog
