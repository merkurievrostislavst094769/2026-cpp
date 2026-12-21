#include "jilog/lexer.hpp"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>

namespace jilog {

namespace {

// Шаблон диагностики §4.8:
// ЖИ-1: строка L, столбец C: <короткая причина>
std::string make_diag(position p, const std::string& reason) {
  return "ЖИ-1: строка " + std::to_string(p.line) + ", столбец " + std::to_string(p.column) + ": " +
         reason;
}

bool is_digit(unsigned char c) {
  return c >= '0' && c <= '9';
}
bool is_hex(unsigned char c) {
  return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}
bool is_ident_start(unsigned char c) {
  return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_';
}
bool is_ident_continue(unsigned char c) {
  return is_ident_start(c) || is_digit(c);
}
int hex_value(unsigned char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

}  // namespace

lexer::lexer(std::string_view text) : text_(text) {}

unsigned char lexer::peek() const {
  return pos_ < text_.size() ? static_cast<unsigned char>(text_[pos_]) : 0;
}

unsigned char lexer::peek_at(std::size_t offset) const {
  std::size_t i = pos_ + offset;
  return i < text_.size() ? static_cast<unsigned char>(text_[i]) : 0;
}

bool lexer::advance_byte() {
  if (pos_ >= text_.size()) return false;
  unsigned char c = static_cast<unsigned char>(text_[pos_]);
  ++pos_;
  if (c == '\n') {
    ++line_;
    column_ = 1;
    return true;
  }
  if (c == '\r') {
    // \r не сдвигает столбец (§4.2).
    return false;
  }
  // Для многобайтовых UTF-8 столбец увеличивается на 1 за кодовую позицию.
  // Мы вызываем advance_byte только для ASCII или для ведущего байта
  // последовательности (когда читаем код-поинт). Для корректного учёта
  // столбцов многобайтовые хвосты не должны увеличивать column_.
  // Реализуем так: advance_byte увеличивает column_ только для байтов,
  // которые не являются continuation-байтами (0x80..0xBF).
  if ((c & 0xC0) != 0x80) {
    ++column_;
  }
  return false;
}

void lexer::fail(const std::string& reason) const {
  throw syntax_error(make_diag(position{line_, column_}, reason));
}

char32_t lexer::read_utf8_codepoint() {
  unsigned char b0 = peek();
  if (b0 < 0x80) {
    advance_byte();
    return static_cast<char32_t>(b0);
  }
  int extra = 0;
  char32_t cp = 0;
  char32_t min_cp = 0;
  if ((b0 & 0xE0) == 0xC0) {
    extra = 1;
    cp = b0 & 0x1F;
    min_cp = 0x80;
  } else if ((b0 & 0xF0) == 0xE0) {
    extra = 2;
    cp = b0 & 0x0F;
    min_cp = 0x800;
  } else if ((b0 & 0xF8) == 0xF0) {
    extra = 3;
    cp = b0 & 0x07;
    min_cp = 0x10000;
  } else {
    fail("недопустимый байт UTF-8");
  }
  advance_byte();  // ведущий байт
  for (int i = 0; i < extra; ++i) {
    unsigned char bx = peek();
    if ((bx & 0xC0) != 0x80) {
      fail("обрезанная последовательность UTF-8");
    }
    cp = (cp << 6) | (bx & 0x3F);
    advance_byte();
  }
  if (cp < min_cp) {
    fail("недопустимая последовательность UTF-8");
  }
  if (cp >= 0xD800 && cp <= 0xDFFF) {
    fail("недопустимый суррогат UTF-8");
  }
  if (cp > 0x10FFFF) {
    fail("недопустимый код-поинт UTF-8");
  }
  return cp;
}

void lexer::skip_whitespace() {
  while (pos_ < text_.size()) {
    unsigned char c = peek();
    if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
      advance_byte();
    } else {
      break;
    }
  }
}

token lexer::read_identifier(position start) {
  token t;
  t.kind = token_kind::identifier;
  t.pos = start;
  while (pos_ < text_.size() && is_ident_continue(peek())) {
    t.text.push_back(static_cast<char>(peek()));
    advance_byte();
  }
  return t;
}

bool lexer::try_read_literal(const char* lit, token_kind kind, position start, token& out) {
  std::size_t len = std::strlen(lit);
  if (pos_ + len > text_.size()) return false;
  for (std::size_t i = 0; i < len; ++i) {
    if (static_cast<unsigned char>(text_[pos_ + i]) != static_cast<unsigned char>(lit[i])) {
      return false;
    }
  }
  // Убедимся, что после литерала не идёт символ идентификатора
  // (иначе "nullx" — это identifier, а не null + x).
  if (pos_ + len < text_.size() &&
      is_ident_continue(static_cast<unsigned char>(text_[pos_ + len]))) {
    return false;
  }
  for (std::size_t i = 0; i < len; ++i) advance_byte();
  out.kind = kind;
  out.pos = start;
  return true;
}

token lexer::read_string(position start) {
  // Открывающая кавычка уже прочитана.
  std::string result;
  while (true) {
    if (pos_ >= text_.size()) {
      fail("ожидался символ '\"' (конец строки)");
    }
    unsigned char c = peek();
    if (c == '"') {
      advance_byte();
      break;
    }
    if (c == '\\') {
      advance_byte();  // обратный слэш
      if (pos_ >= text_.size()) {
        fail("ожидался символ после '\\'");
      }
      unsigned char e = peek();
      switch (e) {
        case '"':
          result.push_back('"');
          advance_byte();
          break;
        case '\\':
          result.push_back('\\');
          advance_byte();
          break;
        case '/':
          result.push_back('/');
          advance_byte();
          break;
        case 'b':
          result.push_back('\b');
          advance_byte();
          break;
        case 'f':
          result.push_back('\f');
          advance_byte();
          break;
        case 'n':
          result.push_back('\n');
          advance_byte();
          break;
        case 'r':
          result.push_back('\r');
          advance_byte();
          break;
        case 't':
          result.push_back('\t');
          advance_byte();
          break;
        case 'u': {
          advance_byte();  // 'u'
          auto read_hex4 = [&]() -> char32_t {
            char32_t v = 0;
            for (int i = 0; i < 4; ++i) {
              if (pos_ >= text_.size() || !is_hex(peek())) {
                fail("ожидались 4 hex-цифры после \\u");
              }
              v = (v << 4) | static_cast<char32_t>(hex_value(peek()));
              advance_byte();
            }
            return v;
          };
          char32_t cp = read_hex4();
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            // Ожидаем пару \uDC00..\uDFFF.
            if (pos_ + 1 < text_.size() && text_[pos_] == '\\' && text_[pos_ + 1] == 'u') {
              advance_byte();  // '\'
              advance_byte();  // 'u'
              char32_t lo = read_hex4();
              if (lo < 0xDC00 || lo > 0xDFFF) {
                fail("ожидалась младшая суррогатная пара");
              }
              char32_t full = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
              // Закодировать full в UTF-8.
              if (full <= 0x7F) {
                result.push_back(static_cast<char>(full));
              } else if (full <= 0x7FF) {
                result.push_back(static_cast<char>(0xC0 | (full >> 6)));
                result.push_back(static_cast<char>(0x80 | (full & 0x3F)));
              } else if (full <= 0xFFFF) {
                result.push_back(static_cast<char>(0xE0 | (full >> 12)));
                result.push_back(static_cast<char>(0x80 | ((full >> 6) & 0x3F)));
                result.push_back(static_cast<char>(0x80 | (full & 0x3F)));
              } else {
                result.push_back(static_cast<char>(0xF0 | (full >> 18)));
                result.push_back(static_cast<char>(0x80 | ((full >> 12) & 0x3F)));
                result.push_back(static_cast<char>(0x80 | ((full >> 6) & 0x3F)));
                result.push_back(static_cast<char>(0x80 | (full & 0x3F)));
              }
            } else {
              fail("ожидалась младшая суррогатная пара");
            }
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            fail("одиночная младшая суррогатная пара");
          } else {
            // Обычный код-поинт: кодируем в UTF-8.
            if (cp <= 0x7F) {
              result.push_back(static_cast<char>(cp));
            } else if (cp <= 0x7FF) {
              result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
              result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            } else {
              result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
              result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
              result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
            }
          }
          break;
        }
        default:
          fail("недопустимая escape-последовательность");
      }
      continue;
    }
    if (c < 0x20) {
      fail("недопустимый управляющий символ в строке");
    }
    if (c < 0x80) {
      result.push_back(static_cast<char>(c));
      advance_byte();
    } else {
      // Многобайтовый UTF-8: читаем код-поинт и кодируем обратно в UTF-8.
      char32_t cp = read_utf8_codepoint();
      if (cp <= 0x7F) {
        result.push_back(static_cast<char>(cp));
      } else if (cp <= 0x7FF) {
        result.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      } else if (cp <= 0xFFFF) {
        result.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      } else {
        result.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        result.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        result.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
      }
    }
  }
  token t;
  t.kind = token_kind::string;
  t.pos = start;
  t.text = std::move(result);
  return t;
}

token lexer::read_number(position start) {
  std::size_t begin = pos_;
  bool has_dot = false;
  bool has_exp = false;

  // Знак минуса.
  if (peek() == '-') advance_byte();

  // Целая часть: 0 или [1-9][0-9]*.
  if (peek() == '0') {
    advance_byte();
    if (is_digit(peek())) {
      fail("недопустим ведущий ноль в числе");
    }
  } else if (is_digit(peek())) {
    while (is_digit(peek())) advance_byte();
  } else {
    fail("ожидалась цифра");
  }

  // Дробная часть.
  if (peek() == '.') {
    has_dot = true;
    advance_byte();
    if (!is_digit(peek())) {
      fail("ожидалась цифра после '.'");
    }
    while (is_digit(peek())) advance_byte();
  }

  // Экспонента.
  if (peek() == 'e' || peek() == 'E') {
    has_exp = true;
    advance_byte();
    if (peek() == '+' || peek() == '-') advance_byte();
    if (!is_digit(peek())) {
      fail("ожидалась цифра в экспоненте");
    }
    while (is_digit(peek())) advance_byte();
  }

  std::string lit(text_.substr(begin, pos_ - begin));

  token t;
  t.pos = start;

  if (!has_dot && !has_exp) {
    // Целое: пытаемся разобрать как int64_t.
    errno = 0;
    char* end = nullptr;
    long long v = std::strtoll(lit.c_str(), &end, 10);
    if (errno == ERANGE || end != lit.c_str() + lit.size()) {
      // Не помещается в int64_t — трактуем как double (§4.3).
      errno = 0;
      double d = std::strtod(lit.c_str(), &end);
      if (errno == ERANGE && (d == HUGE_VAL || d == -HUGE_VAL)) {
        fail("число вне диапазона");
      }
      t.kind = token_kind::number_double;
      t.double_value = d;
      return t;
    }
    t.kind = token_kind::number_int;
    t.int_value = static_cast<std::int64_t>(v);
    return t;
  }

  // Вещественное.
  errno = 0;
  char* end = nullptr;
  double d = std::strtod(lit.c_str(), &end);
  if (errno == ERANGE) {
    if (d == HUGE_VAL || d == -HUGE_VAL) {
      fail("число вне диапазона");
    }
    // Underflow: значение 0.0, без ошибки (§4.3).
    d = 0.0;
  }
  if (std::isinf(d) || std::isnan(d)) {
    fail("число вне диапазона");
  }
  t.kind = token_kind::number_double;
  t.double_value = d;
  return t;
}

token lexer::next() {
  skip_whitespace();
  if (pos_ >= text_.size()) {
    token t;
    t.kind = token_kind::end_of_input;
    t.pos = position{line_, column_};
    return t;
  }
  position start{line_, column_};
  unsigned char c = peek();

  switch (c) {
    case '{':
      advance_byte();
      return token{token_kind::lbrace, start};
    case '}':
      advance_byte();
      return token{token_kind::rbrace, start};
    case '[':
      advance_byte();
      return token{token_kind::lbracket, start};
    case ']':
      advance_byte();
      return token{token_kind::rbracket, start};
    case ':':
      advance_byte();
      return token{token_kind::colon, start};
    case ',':
      advance_byte();
      return token{token_kind::comma, start};
    case '"':
      advance_byte();
      return read_string(start);
    default:
      break;
  }

  if (c == '-' || is_digit(c)) {
    return read_number(start);
  }

  if (is_ident_start(c)) {
    token t;
    if (try_read_literal("null", token_kind::null_literal, start, t)) return t;
    if (try_read_literal("true", token_kind::true_literal, start, t)) return t;
    if (try_read_literal("false", token_kind::false_literal, start, t)) return t;
    return read_identifier(start);
  }

  // '/' вне строки — недопустимый символ (C = 3: комментарии запрещены).
  fail("недопустимый символ");
}

}  // namespace jilog
