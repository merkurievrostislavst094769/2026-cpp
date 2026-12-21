#include <filesystem>

#include "doctest/doctest.h"
#include "lablog/logger.hpp"

using namespace lablog;

namespace {

struct temp_dir {
  std::filesystem::path path;
  temp_dir() {
    path = std::filesystem::temp_directory_path() /
           ("lablog_summary_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(path);
  }
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};

}  // namespace

TEST_CASE("summary: 100 labels -> summary.bin exists, journal truncated, restart works") {
  temp_dir td;
  {
    logger lg(td.path);
    for (int i = 0; i < 100; ++i) {
      lg.record("k" + std::to_string(i), {i});
    }
    CHECK(lg.size() == 100);
    lg.summary();
    CHECK(lg.size() == 100);
    // summary.bin должен существовать.
    CHECK(std::filesystem::exists(td.path / "summary.bin"));
    // журнал обрезан до заголовка (16 байт).
    CHECK(lg.journal_size() == 16);
  }
  {
    logger lg(td.path);
    CHECK(lg.size() == 100);
    for (int i = 0; i < 100; ++i) {
      auto v = lg.read("k" + std::to_string(i));
      REQUIRE(v.has_value());
      CHECK(*v == std::vector<std::int32_t>{i});
    }
  }
}

TEST_CASE("summary: old summary + journal overlay") {
  temp_dir td;
  {
    logger lg(td.path);
    lg.record("a", {1});
    lg.record("b", {2});
    lg.summary();   // summary: a=1, b=2; журнал пуст
    lg.erase("a");  // tombstone в журнале
    lg.record("c", {3});
  }
  {
    logger lg(td.path);
    // Итог: a отсутствует (стёрта), b=2, c=3.
    CHECK(lg.size() == 2);
    CHECK(lg.read("a") == std::nullopt);
    REQUIRE(lg.read("b").has_value());
    CHECK(*lg.read("b") == std::vector<std::int32_t>{2});
    REQUIRE(lg.read("c").has_value());
    CHECK(*lg.read("c") == std::vector<std::int32_t>{3});
  }
}

TEST_CASE("compact: rewrites journal with live labels only") {
  temp_dir td;
  logger lg(td.path);
  lg.record("a", {1});
  lg.record("b", {2});
  lg.record("a", {3});  // перезапись
  lg.erase("b");        // tombstone
  lg.compact();
  CHECK(lg.size() == 1);
  // Журнал теперь содержит только record a = 3 (без истории и tombstone).
  CHECK(lg.journal_size() > 16);
  CHECK(lg.journal_size() < 100);  // должно быть мало
}
