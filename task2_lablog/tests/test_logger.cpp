#include "doctest/doctest.h"

#include <filesystem>

#include "lablog/logger.hpp"

using namespace lablog;

namespace {

struct temp_dir {
  std::filesystem::path path;
  temp_dir() {
    path = std::filesystem::temp_directory_path() /
           ("lablog_logger_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(path);
  }
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};

}  // namespace

TEST_CASE("logger: record/read/erase on empty") {
  temp_dir td;
  logger lg(td.path);
  CHECK(lg.size() == 0);
  CHECK(lg.read("a") == std::nullopt);
  CHECK(lg.erase("a") == std::nullopt);
  CHECK(lg.size() == 0);

  lg.record("a", {1, 2, 3});
  CHECK(lg.size() == 1);
  auto v = lg.read("a");
  REQUIRE(v.has_value());
  CHECK(*v == std::vector<std::int32_t>{1, 2, 3});

  auto prev = lg.record("a", {4, 5});
  REQUIRE(prev.has_value());
  CHECK(*prev == std::vector<std::int32_t>{1, 2, 3});
  CHECK(lg.size() == 1);
  auto v2 = lg.read("a");
  REQUIRE(v2.has_value());
  CHECK(*v2 == std::vector<std::int32_t>{4, 5});

  auto erased = lg.erase("a");
  REQUIRE(erased.has_value());
  CHECK(*erased == std::vector<std::int32_t>{4, 5});
  CHECK(lg.size() == 0);
  CHECK(lg.read("a") == std::nullopt);
}

TEST_CASE("logger: size after sequence") {
  temp_dir td;
  logger lg(td.path);
  lg.record("a", {1});
  lg.record("b", {2});
  lg.record("a", {3});  // перезапись
  CHECK(lg.size() == 2);
  lg.erase("a");
  CHECK(lg.size() == 1);
  lg.record("a", {4});
  CHECK(lg.size() == 2);
}

TEST_CASE("logger: restart preserves state, tombstone works") {
  temp_dir td;
  {
    logger lg(td.path);
    lg.record("a", {1});
    lg.record("b", {2});
    lg.erase("a");
  }
  {
    logger lg(td.path);
    CHECK(lg.size() == 1);
    CHECK(lg.read("a") == std::nullopt);
    auto v = lg.read("b");
    REQUIRE(v.has_value());
    CHECK(*v == std::vector<std::int32_t>{2});
  }
}
