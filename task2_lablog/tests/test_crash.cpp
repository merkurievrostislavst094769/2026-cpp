#include "doctest/doctest.h"

#include <filesystem>

#include "lablog/logger.hpp"

using namespace lablog;

namespace {

struct temp_dir {
  std::filesystem::path path;
  temp_dir() {
    path = std::filesystem::temp_directory_path() /
           ("lablog_crash_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(path);
  }
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};

}  // namespace

TEST_CASE("crash: injected partial write leaves consistent state (C3)") {
  temp_dir td;
  // Пишем первую метку нормально.
  {
    logger lg(td.path);
    lg.record("a", {1});
  }
  // Теперь с хуком: обрываем запись на половине.
  {
    config cfg;
    cfg.fail_after_bytes = 3;  // обрыв после 3 байт записи
    logger lg(td.path, cfg);
    bool threw = false;
    try {
      lg.record("b", {2});
    } catch (const io_error&) {
      threw = true;
    }
    CHECK(threw);
  }
  // Переоткрываем: состояние должно содержать только "a" (первая запись),
  // "b" не применилась (запись оборвана).
  {
    logger lg(td.path);
    CHECK(lg.size() == 1);
    CHECK(lg.read("a").has_value());
    CHECK(!lg.read("b").has_value());
  }
}

TEST_CASE("crash: injected failure after fsync — state consistent") {
  temp_dir td;
  {
    logger lg(td.path);
    lg.record("a", {1});
    lg.record("b", {2});
  }
  // Хук: обрыв на второй записи (после записи "a").
  {
    config cfg;
    cfg.fail_after_bytes = 5;
    logger lg(td.path, cfg);
    bool threw = false;
    try {
      lg.record("c", {3});
    } catch (const io_error&) {
      threw = true;
    }
    CHECK(threw);
  }
  // Переоткрываем: a, b на месте, c нет.
  {
    logger lg(td.path);
    CHECK(lg.size() == 2);
    CHECK(lg.read("a").has_value());
    CHECK(lg.read("b").has_value());
    CHECK(!lg.read("c").has_value());
  }
}
