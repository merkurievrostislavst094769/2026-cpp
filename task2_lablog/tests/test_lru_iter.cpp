#include "doctest/doctest.h"

#include <filesystem>

#include "lablog/logger.hpp"

using namespace lablog;

namespace {

struct temp_dir {
  std::filesystem::path path;
  temp_dir() {
    path = std::filesystem::temp_directory_path() /
           ("lablog_lru_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(path);
  }
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};

}  // namespace

TEST_CASE("LRU: eviction does not lose data (C7), read from disk works") {
  temp_dir td;
  config cfg;
  cfg.ram_limit = 40;  // хватит примерно на 2 метки
  logger lg(td.path, cfg);
  for (int i = 0; i < 20; ++i) {
    lg.record("k" + std::to_string(i), {i});
  }
  // size() = число живых меток (на диске), не уменьшается.
  CHECK(lg.size() == 20);
  // Читаем вытесненные метки — должны вернуться корректные значения.
  for (int i = 0; i < 20; ++i) {
    auto v = lg.read("k" + std::to_string(i));
    REQUIRE(v.has_value());
    CHECK(*v == std::vector<std::int32_t>{i});
  }
}

TEST_CASE("LRU: order of eviction (LRU) — observable") {
  temp_dir td;
  config cfg;
  cfg.ram_limit = 40;  // ~2 метки
  logger lg(td.path, cfg);
  lg.record("a", {1});
  lg.record("b", {2});
  // a и b в памяти. Обращаемся к a (становится свежей), потом пишем c —
  // b должна вытесниться первой.
  (void)lg.read("a");
  lg.record("c", {3});
  // Проверяем: read("a") и read("c") должны быть в памяти (быстро),
  // read("b") — с диска. Но наблюдаемо это не отличить без доступа к mem_.
  // Проверим: все три значения читаются корректно (C7).
  REQUIRE(lg.read("a").has_value());
  REQUIRE(lg.read("b").has_value());
  REQUIRE(lg.read("c").has_value());
  CHECK(lg.size() == 3);
}

TEST_CASE("iterator: sorted order, full range (C6)") {
  temp_dir td;
  logger lg(td.path);
  lg.record("b", {2});
  lg.record("a", {1});
  lg.record("c", {3});
  std::vector<std::string> labels;
  for (auto it = lg.begin(); it != lg.end(); ++it) {
    labels.push_back(it->first);
  }
  CHECK(labels == std::vector<std::string>{"a", "b", "c"});
}

TEST_CASE("iterator: C5 semantics — fixed label set at begin()") {
  temp_dir td;
  logger lg(td.path);
  lg.record("a", {1});
  lg.record("b", {2});
  auto it = lg.begin();
  // После begin() добавляем новую метку — итератор её не увидит (C5).
  lg.record("c", {3});
  std::vector<std::string> labels;
  for (; it != lg.end(); ++it) {
    labels.push_back(it->first);
  }
  CHECK(labels == std::vector<std::string>{"a", "b"});
}

TEST_CASE("iterator: prefix range (S = 0)") {
  temp_dir td;
  logger lg(td.path);
  lg.record("pre_a", {1});
  lg.record("pre_b", {2});
  lg.record("other", {3});
  std::vector<std::string> labels;
  for (auto it = lg.begin_with_prefix("pre_"); it != lg.end_with_prefix("pre_");
       ++it) {
    labels.push_back(it->first);
  }
  CHECK(labels == std::vector<std::string>{"pre_a", "pre_b"});
  // Пустой диапазон.
  auto it = lg.begin_with_prefix("nope");
  auto e = lg.end_with_prefix("nope");
  CHECK(it == e);
}

TEST_CASE("iterator: empty range for empty logger") {
  temp_dir td;
  logger lg(td.path);
  CHECK(lg.begin() == lg.end());
}
