#include "lablog/logger.hpp"

#include <utility>

namespace lablog {

logger::logger(std::filesystem::path dir, config cfg)
    : dir_(std::move(dir)), cfg_(cfg), journal_(dir_) {
  // Восстанавливаем память из журнала: операции применяются по порядку.
  for (const auto& op : journal_.operations()) {
    apply_operation(op);
  }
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
  // Сначала — журнал, потом — память (C1).
  journal_.append(op);
  std::optional<value_t> prev;
  auto it = mem_.find(label);
  if (it != mem_.end()) {
    prev = it->second;
  }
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
  if (it == mem_.end()) {
    return std::nullopt;
  }
  operation op;
  op.op_kind = operation::kind::erase;
  op.label = label;
  journal_.append(op);
  std::optional<value_t> prev = it->second;
  mem_.erase(it);
  return prev;
}

}  // namespace lablog
