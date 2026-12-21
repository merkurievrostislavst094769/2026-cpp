#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "lablog/errors.hpp"
#include "lablog/types.hpp"

namespace lablog {

struct operation {
  enum class kind { record, erase };
  kind op_kind;
  label_t label;
  value_t value;  // для erase — пусто
};

// Заголовок файла журнала: 16 байт (магия LABL + версия u32 + 8 reserved).
class journal {
 public:
  explicit journal(const std::filesystem::path& dir);

  void append(const operation& op);
  const std::vector<operation>& operations() const noexcept { return ops_; }
  std::size_t file_size() const;
  const std::filesystem::path& path() const noexcept { return path_; }
  std::size_t truncate_to_last_valid();

  // Обрезать файл до заголовка (16 байт). Используется после summary().
  void truncate_to_header();

  // Тестовый хук: обрывать append после N байт (0 = выключен).
  void set_fail_after_bytes(std::size_t n) { fail_after_bytes_ = n; }

  // Перезаписать файл журнала: заголовок + операции (атомарно через
  // temp-файл + fsync + rename). Используется в compact() и summary()
  // для перезаписи.
  void rewrite_with(const std::vector<operation>& ops);

  // Прочитать операции из произвольного файла того же формата
  // (journal.bin или summary.bin). Бросает corrupt_error/unknown_version.
  static std::vector<operation> read_operations(const std::filesystem::path& file);

  // Проверить/прочитать заголовок файла; бросает при несоответствии.
  static void check_header(const std::filesystem::path& file);

 private:
  std::filesystem::path dir_;
  std::filesystem::path path_;
  std::vector<operation> ops_;
  std::size_t valid_end_ = 16;
  std::size_t fail_after_bytes_ = 0;

  void ensure_header();
  void load();
  void append_raw(std::uint32_t len, std::uint32_t fletcher,
                  const std::string& payload);
};

}  // namespace lablog
