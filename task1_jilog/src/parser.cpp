#include "jilog/parser.hpp"

#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace jilog {

namespace {

std::string diag(position p, const std::string& reason) {
  return "ЖИ-1: строка " + std::to_string(p.line) + ", столбец " + std::to_string(p.column) + ": " +
         reason;
}

}  // namespace

reader::reader(options opts) : opts_(opts) {}

node reader::parse(std::string_view text) {
  lexer lx(text);
  token first = lx.next();
  if (first.kind == token_kind::end_of_input) {
    throw syntax_error(diag(first.pos, "ожидалось значение"));
  }
  node result = parse_value(lx, 1, first);
  token tail = lx.next();
  if (tail.kind != token_kind::end_of_input) {
    throw syntax_error(diag(tail.pos, "недопустимый текст после значения"));
  }
  return result;
}

node reader::parse_stream(std::istream& in) {
  std::ostringstream oss;
  oss << in.rdbuf();
  return parse(oss.str());
}

node reader::parse_value(lexer& lx, std::size_t depth, token first) {
  switch (first.kind) {
    case token_kind::null_literal:
      return node();
    case token_kind::true_literal:
      return node(true);
    case token_kind::false_literal:
      return node(false);
    case token_kind::number_int:
      return node(first.int_value);
    case token_kind::number_double:
      return node(first.double_value);
    case token_kind::string:
      return node(std::move(first.text));
    case token_kind::lbracket:
      return parse_list(lx, depth, first.pos);
    case token_kind::lbrace:
      return parse_table(lx, depth, first.pos);
    case token_kind::identifier:
      // При C = 3 identifier допустим только как ключ таблицы,
      // но не как значение.
      throw syntax_error(diag(first.pos, "недопустимый идентификатор"));
    case token_kind::end_of_input:
      throw syntax_error(diag(first.pos, "ожидалось значение"));
    default:
      throw syntax_error(diag(first.pos, "недопустимый токен"));
  }
}

node reader::parse_list(lexer& lx, std::size_t depth, position open_pos) {
  if (depth > opts_.max_depth) {
    throw syntax_error(diag(open_pos, "недопустимая глубина вложенности"));
  }
  std::vector<node> items;

  token t = lx.next();
  if (t.kind == token_kind::rbracket) {
    return node(std::move(items));
  }

  while (true) {
    items.push_back(parse_value(lx, depth + 1, t));

    token sep = lx.next();
    if (sep.kind == token_kind::rbracket) {
      break;
    }
    if (sep.kind != token_kind::comma) {
      throw syntax_error(diag(sep.pos, "ожидалась ',' или ']'"));
    }
    t = lx.next();
    if (t.kind == token_kind::rbracket) {
      throw syntax_error(diag(t.pos, "недопустима висячая запятая"));
    }
  }

  return node(std::move(items));
}

node reader::parse_table(lexer& lx, std::size_t depth, position open_pos) {
  if (depth > opts_.max_depth) {
    throw syntax_error(diag(open_pos, "недопустимая глубина вложенности"));
  }
  std::vector<std::pair<std::string, node>> entries;
  std::map<std::string, std::size_t> seen;

  token t = lx.next();
  if (t.kind == token_kind::rbrace) {
    return node::make_table(std::move(entries));
  }

  while (true) {
    std::string key;
    if (t.kind == token_kind::string) {
      key = std::move(t.text);
    } else if (t.kind == token_kind::identifier) {
      // C = 3: bare key допустим только в таблице, только как ключ.
      key = std::move(t.text);
    } else {
      throw syntax_error(diag(t.pos, "ожидался ключ таблицы"));
    }

    token colon = lx.next();
    if (colon.kind != token_kind::colon) {
      throw syntax_error(diag(colon.pos, "ожидалось ':' после ключа"));
    }

    token value_first = lx.next();
    node value = parse_value(lx, depth + 1, value_first);

    // B = 1: первое вхождение действует, поздние игнорируются.
    if (seen.find(key) == seen.end()) {
      seen.emplace(key, entries.size());
      entries.emplace_back(std::move(key), std::move(value));
    }

    token sep = lx.next();
    if (sep.kind == token_kind::rbrace) {
      break;
    }
    if (sep.kind != token_kind::comma) {
      throw syntax_error(diag(sep.pos, "ожидалась ',' или '}'"));
    }
    t = lx.next();
    if (t.kind == token_kind::rbrace) {
      throw syntax_error(diag(t.pos, "недопустима висячая запятая"));
    }
  }

  return node::make_table(std::move(entries));
}

}  // namespace jilog
