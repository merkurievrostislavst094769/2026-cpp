#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include "doctest/doctest.h"
#include "lablog/logger.hpp"

using namespace lablog;

namespace {

struct temp_dir {
  std::filesystem::path path;
  temp_dir() {
    path = std::filesystem::temp_directory_path() /
           ("lablog_oracle_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)));
    std::filesystem::create_directories(path);
  }
  ~temp_dir() {
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
  }
};

// Детерминированный ГПСЧ.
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

}  // namespace

TEST_CASE("oracle: random 2000 operations match std::map model") {
  for (int seed = 0; seed < 3; ++seed) {
    temp_dir td;
    logger lg(td.path);
    std::map<label_t, value_t> model;
    rng r(static_cast<std::uint64_t>(seed) * 12345 + 1);

    for (int i = 0; i < 2000; ++i) {
      int op = static_cast<int>(r.next() % 3);
      label_t label = "k" + std::to_string(r.next_index(50));
      if (op == 0) {
        // record
        value_t v;
        int len = static_cast<int>(r.next() % 4) + 1;
        for (int k = 0; k < len; ++k) v.push_back(static_cast<std::int32_t>(r.next() % 1000));
        auto prev = lg.record(label, v);
        auto it = model.find(label);
        if (it != model.end()) {
          REQUIRE(prev.has_value());
          CHECK(*prev == it->second);
        } else {
          CHECK(!prev.has_value());
        }
        model[label] = v;
      } else if (op == 1) {
        // erase
        auto prev = lg.erase(label);
        auto it = model.find(label);
        if (it != model.end()) {
          REQUIRE(prev.has_value());
          CHECK(*prev == it->second);
          model.erase(it);
        } else {
          CHECK(!prev.has_value());
        }
      } else {
        // read
        auto v = lg.read(label);
        auto it = model.find(label);
        if (it != model.end()) {
          REQUIRE(v.has_value());
          CHECK(*v == it->second);
        } else {
          CHECK(!v.has_value());
        }
      }
      CHECK(lg.size() == model.size());
    }

    // Обход итератором совпадает с моделью.
    std::vector<label_t> iter_labels;
    for (auto it = lg.begin(); it != lg.end(); ++it) iter_labels.push_back(it->first);
    std::vector<label_t> model_labels;
    for (const auto& [k, v] : model) model_labels.push_back(k);
    CHECK(iter_labels == model_labels);

    // Переоткрытие и повторная сверка.
    {
      logger lg2(td.path);
      CHECK(lg2.size() == model.size());
      for (const auto& [k, v] : model) {
        auto got = lg2.read(k);
        REQUIRE(got.has_value());
        CHECK(*got == v);
      }
    }
  }
}
