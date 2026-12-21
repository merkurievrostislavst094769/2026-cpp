#include "lablog/logger.hpp"
#include "lablog/fletcher.hpp"

#include <cstdio>
#include <fstream>
#include <utility>

namespace lablog {

namespace {

constexpr unsigned char kMagic[4] = {'L', 'A', 'B', 'L'};
constexpr std::uint32_t kVersion = 1;

void put_u32(std::string& out, std::uint32_t v) {
  out.push_back(static_cast<char>(v & 0xFF));
  out.push_back(static_cast<char>((v >> 8) & 0xFF));
  out.push_back(static_cast<char>((v >> 16) & 0xFF));
  out.push_back(static_cast<char>((v >> 24) & 0xFF));
}

}  // namespace

logger::logger(std::filesystem::path dir, config cfg)
    : dir_(std::move(dir)), cfg_(cfg), journal_(dir_) {
  // 1. Если есть summary.bin — читаем его (живые метки на момент сводки).
  std::filesystem::path summary_path = dir_ / "summary.bin";
  if (std::filesystem::exists(summary_path)) {
    auto ops = journal::read_operations(summary_path);
    for (const auto& op : ops) apply_operation(op);
  }
  // 2. Применяем операции журнала поверх.
  for (const auto& op : journal_.operations()) apply_operation(op);
}

void logger::apply_operation(const operation& op) {
  if (op.op_kind == operation::kind::record) {
    mem_[op.label] = op.value;
  } else {
    mem_.erase(op.label);
  }
}

std::optional<value_t> logger::record(const label_t& label,
                                       const value_t& value) {
  operation op;
  op.op_kind = operation::kind::record;
  op.label = label;
  op.value = value;
  journal_.append(op);
  std::optional<value_t> prev;
  auto it = mem_.find(label);
  if (it != mem_.end()) prev = it->second;
  mem_[label] = value;
  return prev;
}

std::optional<value_t> logger::read(const label_t& label) const {
  auto it = mem_.find(label);
  if (it == mem_.end()) return std::nullopt;
  return it->second;
}

std::optional<value_t> logger::erase(const label_t& label) {
  auto it = mem_.find(label);
  if (it == mem_.end()) return std::nullopt;
  operation op;
  op.op_kind = operation::kind::erase;
  op.label = label;
  journal_.append(op);
  std::optional<value_t> prev = it->second;
  mem_.erase(it);
  return prev;
}

void logger::summary() {
  // Записываем summary.bin: заголовок + записи record для всех живых меток
  // в отсортированном порядке (std::map уже отсортирован).
  std::vector<operation> ops;
  ops.reserve(mem_.size());
  for (const auto& [label, value] : mem_) {
    operation op;
    op.op_kind = operation::kind::record;
    op.label = label;
    op.value = value;
    ops.push_back(std::move(op));
  }
  std::filesystem::path summary_path = dir_ / "summary.bin";
  // Пишем через journal::rewrite_with? Он пишет в path_ (journal.bin).
  // Сделаем отдельно: используем временный journal-объект? Проще —
  // скопируем логику: пишем во временный файл, fsync, rename.
  // Воспользуемся journal::read_operations-совместимым форматом.
  // Проще: создадим временный файл summary.bin.tmp, запишем, rename.
  // Для этого используем journal::rewrite_with на копии? Нет.
  // Реализуем напрямую:
  {
    // Формируем содержимое.
    std::string data;
    data.append(reinterpret_cast<const char*>(kMagic), 4);
    put_u32(data, kVersion);
    data.append(8, '\0');
    for (const auto& op : ops) {
      // Кодируем operation как payload.
      std::string payload;
      payload.push_back(op.op_kind == operation::kind::record ? '\x01' : '\x02');
      put_u32(payload, static_cast<std::uint32_t>(op.label.size()));
      payload += op.label;
      if (op.op_kind == operation::kind::record) {
        put_u32(payload, static_cast<std::uint32_t>(op.value.size()));
        for (std::int32_t v : op.value) put_u32(payload, static_cast<std::uint32_t>(v));
      }
      std::uint32_t f = fletcher32(payload);
      put_u32(data, static_cast<std::uint32_t>(payload.size()));
      put_u32(data, f);
      data += payload;
    }
    std::filesystem::path tmp = summary_path;
    tmp += ".tmp";
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
    out.close();
  }
  // rename
  std::filesystem::path tmp = summary_path;
  tmp += ".tmp";
  std::rename(tmp.c_str(), summary_path.c_str());
  // Обрезаем журнал до заголовка.
  journal_.truncate_to_header();
}

void logger::compact() {
  // Перезаписываем journal.bin живыми метками (record для каждой),
  // без истории и tombstone.
  std::vector<operation> ops;
  ops.reserve(mem_.size());
  for (const auto& [label, value] : mem_) {
    operation op;
    op.op_kind = operation::kind::record;
    op.label = label;
    op.value = value;
    ops.push_back(std::move(op));
  }
  journal_.rewrite_with(ops);
}

}  // namespace lablog
