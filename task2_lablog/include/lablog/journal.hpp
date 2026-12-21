#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <variant>
#include <vector>

#include "lablog/errors.hpp"
#include "lablog/types.hpp"

namespace lablog {

// Одна операция журнала (payload).
struct operation {
  enum class kind { record, erase };
  kind op_kind;
  label_t label;
  value_t value;  // для erase — пусто
};

// Заголовок файла журнала: 16 байт.
struct journal_header {
  std::uint32_t version = 1;
  // магия и reserved — фиксированные, см. journal.cpp
};

// Файл журнала: append-запись с Fletcher-32, чтение с проверкой,
// восстановление при обрыве хвоста.
class journal {
 public:
  // Открыть/создать journal.bin в каталоге dir.
  // Если файла нет — создаём с заголовком.
  // Если файл есть — проверяем заголовок и читаем все валидные записи
  // (операции возвращаются в порядке следования).
  explicit journal(const std::filesystem::path& dir);

  // Дописать операцию. Бросает io_error при ошибке записи.
  // F = 0: fsync после каждой записи.
  void append(const operation& op);

  // Все валидные операции, прочитанные при открытии / после append.
  // (для восстановления состояния в памяти)
  const std::vector<operation>& operations() const noexcept {
    return ops_;
  }

  // Размер файла journal.bin (байт).
  std::size_t file_size() const;

  // Путь к journal.bin.
  const std::filesystem::path& path() const noexcept { return path_; }

  // Обрезать файл до последней валидной записи (после восстановления).
  // Возвращает новый размер файла.
  std::size_t truncate_to_last_valid();

 private:
  std::filesystem::path dir_;
  std::filesystem::path path_;
  std::vector<operation> ops_;
  std::size_t valid_end_ = 16;  // смещение конца последней валидной записи

  void ensure_header();
  void load();
  void append_raw(std::uint32_t len, std::uint32_t fletcher,
                  const std::string& payload);
};

}  // namespace lablog
