#include "jilog/writer.hpp"

#include <cmath>
#include <cstdio>
#include <string>

namespace jilog {

namespace {

// Глубина не нужна для компактного режима, но нужна для отступного.

}  // namespace

writer::writer(options opts) : opts_(opts) {}

void writer::dump_string(const std::string& s, std::string& out) const {
  out.push_back('"');
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\b': out += "\\b"; break;
      case '\f': out += "\\f"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[7];
          std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
        break;
    }
  }
  out.push_back('"');
}

void writer::dump_number_int(std::int64_t v, std::string& out) const {
  out += std::to_string(v);
}

void writer::dump_number_double(double v, std::string& out) const {
  // A = 0: мантисса с точкой, без хвостовых нулей, но не менее одной цифры
  // после точки; целое значение -> X.0; минус-ноль не выводится как -0
  // (хотя для A = 0 в узле хранится целое 0, но double тоже может прийти).
  if (v == 0.0) {
    // +0.0 и -0.0 для A = 0 -> "0.0"? В спеке: -0 для A = 0 хранится
    // как целое 0. Но double-ноль может прийти из double-литерала 0.0.
    // По §4.4: вещественное целое значение выводится как X.0.
    out += "0.0";
    return;
  }
  // Проверим, целое ли значение.
  double r = std::round(v);
  if (r == v && std::fabs(v) < 1e15) {
    // Целое вещественное -> X.0.
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.0f.0", v);
    out += buf;
    return;
  }
  // Иначе — минимальное представление с точкой, без хвостовых нулей.
  // Используем %g с достаточной точностью, потом при необходимости добавим .0.
  char buf[64];
  std::snprintf(buf, sizeof(buf), "%.17g", v);
  std::string s(buf);
  // Убедимся, что есть точка (или e).
  if (s.find('.') == std::string::npos && s.find('e') == std::string::npos &&
      s.find('E') == std::string::npos) {
    s += ".0";
  }
  // Уберём хвостовые нули после точки, но оставим хотя бы одну цифру.
  auto dot = s.find('.');
  if (dot != std::string::npos) {
    auto epos = s.find_first_of("eE", dot);
    std::string frac = (epos == std::string::npos)
                           ? s.substr(dot + 1)
                           : s.substr(dot + 1, epos - dot - 1);
    while (frac.size() > 1 && frac.back() == '0') frac.pop_back();
    std::string prefix = s.substr(0, dot + 1);
    std::string suffix = (epos == std::string::npos) ? "" : s.substr(epos);
    s = prefix + frac + suffix;
  }
  out += s;
}

void writer::dump_list(const node& n, std::string& out,
                       std::size_t depth) const {
  // Узнать размер списка: через operator[] до исключения.
  // Лучше — через отдельный метод, но пока так: пробуем индексы.
  // В node нет size() для списка — добавим через итерацию по индексам
  // до первого type_error.
  out.push_back('[');
  std::size_t i = 0;
  bool first = true;
  while (true) {
    const node* item = nullptr;
    try {
      item = &n[i];
    } catch (const type_error&) {
      break;
    }
    if (first) {
      first = false;
    } else {
      out.push_back(',');
    }
    if (opts_.pretty) {
      out.push_back('\n');
      out.append((depth + 1) * opts_.indent, ' ');
    }
    dump_value(*item, out, depth + 1);
    ++i;
  }
  if (!first && opts_.pretty) {
    out.push_back('\n');
    out.append(depth * opts_.indent, ' ');
  }
  out.push_back(']');
}

void writer::dump_table(const node& n, std::string& out,
                        std::size_t depth) const {
  out.push_back('{');
  // В node нет прямого доступа к парам — нужно добавить метод.
  // Пока используем обход через известные ключи невозможно;
  // добавим метод pairs() в node (см. ниже).
  const auto& pairs = n.as_table_pairs();
  bool first = true;
  for (const auto& kv : pairs) {
    if (first) {
      first = false;
    } else {
      out.push_back(',');
    }
    if (opts_.pretty) {
      out.push_back('\n');
      out.append((depth + 1) * opts_.indent, ' ');
    }
    dump_string(kv.first, out);
    out.push_back(':');
    if (opts_.pretty) out.push_back(' ');
    dump_value(kv.second, out, depth + 1);
  }
  if (!first && opts_.pretty) {
    out.push_back('\n');
    out.append(depth * opts_.indent, ' ');
  }
  out.push_back('}');
}

void writer::dump_value(const node& n, std::string& out,
                        std::size_t depth) const {
  switch (n.get_kind()) {
    case node::kind::blank:
      out += "null";
      break;
    case node::kind::flag:
      out += n.as_flag() ? "true" : "false";
      break;
    case node::kind::number: {
      // A = 0: int64 или double. Проверим через as_int / as_double.
      // Если as_int не бросает — целое.
      try {
        dump_number_int(n.as_int(), out);
      } catch (const type_error&) {
        dump_number_double(n.as_double(), out);
      }
      break;
    }
    case node::kind::text:
      dump_string(n.as_text(), out);
      break;
    case node::kind::list:
      dump_list(n, out, depth);
      break;
    case node::kind::table:
      dump_table(n, out, depth);
      break;
  }
}

std::string writer::dump(const node& n) const {
  std::string out;
  dump_value(n, out, 0);
  out.push_back('\n');
  return out;
}

std::ostream& operator<<(std::ostream& os, const node& n) {
  writer w;
  os << w.dump(n);
  return os;
}

}  // namespace jilog
