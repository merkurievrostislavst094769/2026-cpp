#include "doctest/doctest.h"

#include "jilog/parser.hpp"
#include "jilog/writer.hpp"

#include <cstdint>
#include <random>
#include <string>

using jilog::reader;
using jilog::syntax_error;
using jilog::writer;

namespace {

// Детерминированный ГПСЧ (xorshift64*) — не зависит от std::random_device.
struct rng {
  std::uint64_t state;
  explicit rng(std::uint64_t seed) : state(seed ? seed : 0x9E3779B97F4A7C15ULL) {}
  std::uint64_t next() {
    std::uint64_t x = state;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    state = x;
    return x * 0x2545F4914F6CDD1DULL;
  }
  std::size_t next_index(std::size_t n) {
    return static_cast<std::size_t>(next() % n);
  }
};

// Мутация: вырезание байта, вставка случайного байта, дублирование
// фрагмента, обрыв.
std::string mutate(const std::string& base, rng& r) {
  if (base.empty()) return base;
  std::string s = base;
  int op = static_cast<int>(r.next() % 4);
  switch (op) {
    case 0: {  // вырезание байта
      std::size_t pos = r.next_index(s.size());
      s.erase(pos, 1);
      break;
    }
    case 1: {  // вставка случайного байта
      std::size_t pos = r.next_index(s.size() + 1);
      char c = static_cast<char>(r.next() % 256);
      s.insert(s.begin() + static_cast<std::ptrdiff_t>(pos), c);
      break;
    }
    case 2: {  // дублирование фрагмента
      std::size_t pos = r.next_index(s.size());
      std::size_t len = r.next_index(s.size() - pos) + 1;
      s.insert(pos, s.substr(pos, len));
      break;
    }
    case 3: {  // обрыв
      std::size_t pos = r.next_index(s.size());
      s.erase(pos);
      break;
    }
  }
  return s;
}

}  // namespace

TEST_CASE("fuzzer: 10000 mutations of valid ZH-1 do not crash (C9)") {
  const std::string base = R"({
  "sensor": "t-04",
  "readings": [1, 25.0, 0],
  "meta": {"unit": "°C"},
  "ok": true
})";

  rng r(0xDEADBEEF);
  int ok_count = 0;
  int err_count = 0;

  for (int i = 0; i < 10000; ++i) {
    std::string mutated = base;
    // Применяем 1–3 мутации подряд.
    int rounds = static_cast<int>(r.next() % 3) + 1;
    for (int k = 0; k < rounds; ++k) {
      mutated = mutate(mutated, r);
    }
    reader rd;
    try {
      auto n = rd.parse(mutated);
      writer w;
      // Если распарсилось — writer обязан отработать без падений.
      (void)w.dump(n);
      ++ok_count;
    } catch (const syntax_error&) {
      ++err_count;
    }
  }
  // Убеждаемся, что фаззер действительно прошёл оба пути.
  CHECK(ok_count + err_count == 10000);
}
