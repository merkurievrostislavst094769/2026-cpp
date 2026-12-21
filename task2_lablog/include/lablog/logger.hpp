#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <vector>

#include "lablog/errors.hpp"
#include "lablog/journal.hpp"
#include "lablog/types.hpp"

namespace lablog {

struct config {
  std::size_t ram_limit = 1024 * 1024;
};

class logger {
 public:
  explicit logger(std::filesystem::path dir, config cfg = {});

  std::optional<value_t> record(const label_t& label, const value_t& value);
  std::optional<value_t> read(const label_t& label) const;
  std::optional<value_t> erase(const label_t& label);

  std::size_t size() const noexcept { return mem_.size(); }
  std::size_t journal_size() const { return journal_.file_size(); }

  // Полный снимок состояния в файл-сводку + обрезка журнала до заголовка.
  void summary();

  // Уплотнение: перезаписать журнал живыми метками (без истории/tombstone).
  void compact();

  const std::filesystem::path& dir() const noexcept { return dir_; }

 private:
  std::filesystem::path dir_;
  config cfg_;
  journal journal_;
  std::map<label_t, value_t> mem_;

  void apply_operation(const operation& op);
};

}  // namespace lablog
