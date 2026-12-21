#include "lablog/logger.hpp"
#include "lablog/fletcher.hpp"

#include <algorithm>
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

std::size_t value_bytes(const value_t& v) { return 4 + v.size() * 4; }

}  // namespace

logger::logger(std::filesystem::path dir, config cfg)
    : dir_(std::move(dir)), cfg_(cfg), journal_(dir_) {
  journal_.set_fail_after_bytes(cfg_.fail_after_bytes);
  std::filesystem::path summary_path = dir_ / "summary.bin";
  if (std::filesystem::exists(summary_path)) {
    auto ops = journal::read_operations(summary_path);
    for (const auto& op : ops) apply_operation(op);
  }
  for (const auto& op : journal_.operations()) apply_operation(op);
}

void logger::apply_operation(const operation& op) {
  if (op.op_kind == operation::kind::record) {
    auto it = lru_index_.find(op.label);
    if (it != lru_index_.end()) {
      lru_.erase(it->second);
    }
    lru_.push_back(op.label);
    lru_index_[op.label] = std::prev(lru_.end());
    mem_[op.label] = op.value;
  } else {
    auto it = lru_index_.find(op.label);
    if (it != lru_index_.end()) {
      lru_.erase(it->second);
      lru_index_.erase(it);
    }
    mem_.erase(op.label);
  }
  evict_if_needed();
}

void logger::touch(const label_t& label) {
  auto it = lru_index_.find(label);
  if (it == lru_index_.end()) return;
  lru_.erase(it->second);
  lru_.push_back(label);
  lru_index_[label] = std::prev(lru_.end());
}

void logger::evict_if_needed() {
  std::size_t total = 0;
  for (const auto& [k, v] : mem_) total += value_bytes(v);
  while (total > cfg_.ram_limit && !lru_.empty()) {
    label_t victim = lru_.front();
    lru_.pop_front();
    lru_index_.erase(victim);
    auto it = mem_.find(victim);
    if (it != mem_.end()) {
      total -= value_bytes(it->second);
      mem_.erase(it);
    }
  }
}

std::optional<value_t> logger::read_from_disk(const label_t& label) const {
  std::optional<value_t> result;
  std::filesystem::path summary_path = dir_ / "summary.bin";
  if (std::filesystem::exists(summary_path)) {
    for (const auto& op : journal::read_operations(summary_path)) {
      if (op.label == label && op.op_kind == operation::kind::record) {
        result = op.value;
      }
    }
  }
  for (const auto& op : journal_.operations()) {
    if (op.label == label) {
      if (op.op_kind == operation::kind::record) {
        result = op.value;
      } else {
        result = std::nullopt;
      }
    }
  }
  return result;
}

std::vector<label_t> logger::collect_labels() const {
  std::vector<label_t> result;
  for (const auto& l : lru_) result.push_back(l);
  std::filesystem::path summary_path = dir_ / "summary.bin";
  if (std::filesystem::exists(summary_path)) {
    for (const auto& op : journal::read_operations(summary_path)) {
      if (op.op_kind == operation::kind::record) {
        result.push_back(op.label);
      } else {
        result.erase(std::remove(result.begin(), result.end(), op.label),
                     result.end());
      }
    }
  }
  for (const auto& op : journal_.operations()) {
    if (op.op_kind == operation::kind::record) {
      result.push_back(op.label);
    } else {
      result.erase(std::remove(result.begin(), result.end(), op.label),
                   result.end());
    }
  }
  std::sort(result.begin(), result.end());
  result.erase(std::unique(result.begin(), result.end()), result.end());
  return result;
}

std::size_t logger::size() const {
  return collect_labels().size();
}

std::optional<value_t> logger::record(const label_t& label,
                                       const value_t& value) {
  // prev ищем ДО append: иначе read_from_disk увидит только что
  // добавленную запись и вернёт её как «прежнее значение».
  std::optional<value_t> prev;
  auto it = mem_.find(label);
  if (it != mem_.end()) {
    prev = it->second;
  } else {
    prev = read_from_disk(label);
  }

  operation op;
  op.op_kind = operation::kind::record;
  op.label = label;
  op.value = value;
  journal_.append(op);

  mem_[label] = value;
  touch(label);
  evict_if_needed();
  return prev;
}

std::optional<value_t> logger::read(const label_t& label) const {
  auto it = mem_.find(label);
  if (it != mem_.end()) {
    const_cast<logger*>(this)->touch(label);
    return it->second;
  }
  return read_from_disk(label);
}

std::optional<value_t> logger::erase(const label_t& label) {
  std::optional<value_t> prev;
  auto it = mem_.find(label);
  if (it != mem_.end()) {
    prev = it->second;
  } else {
    prev = read_from_disk(label);
  }
  if (!prev.has_value()) return std::nullopt;

  operation op;
  op.op_kind = operation::kind::erase;
  op.label = label;
  journal_.append(op);

  mem_.erase(label);
  auto lit = lru_index_.find(label);
  if (lit != lru_index_.end()) {
    lru_.erase(lit->second);
    lru_index_.erase(lit);
  }
  return prev;
}

void logger::summary() {
  std::vector<operation> ops;
  for (const auto& label : collect_labels()) {
    auto v = read(label);
    if (v.has_value()) {
      operation op;
      op.op_kind = operation::kind::record;
      op.label = label;
      op.value = *v;
      ops.push_back(std::move(op));
    }
  }
  std::filesystem::path summary_path = dir_ / "summary.bin";
  std::string data;
  data.append(reinterpret_cast<const char*>(kMagic), 4);
  put_u32(data, kVersion);
  data.append(8, '\0');
  for (const auto& op : ops) {
    std::string payload;
    payload.push_back('\x01');
    put_u32(payload, static_cast<std::uint32_t>(op.label.size()));
    payload += op.label;
    put_u32(payload, static_cast<std::uint32_t>(op.value.size()));
    for (std::int32_t v : op.value) put_u32(payload, static_cast<std::uint32_t>(v));
    std::uint32_t f = fletcher32(payload);
    put_u32(data, static_cast<std::uint32_t>(payload.size()));
    put_u32(data, f);
    data += payload;
  }
  std::filesystem::path tmp = summary_path;
  tmp += ".tmp";
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.flush();
  }
  std::rename(tmp.c_str(), summary_path.c_str());
  journal_.truncate_to_header();
}

void logger::compact() {
  std::vector<operation> ops;
  for (const auto& label : collect_labels()) {
    auto v = read(label);
    if (v.has_value()) {
      operation op;
      op.op_kind = operation::kind::record;
      op.label = label;
      op.value = *v;
      ops.push_back(std::move(op));
    }
  }
  journal_.rewrite_with(ops);
}

// -------------------- Итератор --------------------

logger::iterator::reference logger::iterator::operator*() const {
  cached_.first = (*labels_)[index_];
  auto v = owner_->read(cached_.first);
  cached_.second = v.value_or(value_t{});
  return cached_;
}

logger::iterator::pointer logger::iterator::operator->() const {
  return &(**this);
}

logger::iterator& logger::iterator::operator++() {
  ++index_;
  return *this;
}

logger::iterator logger::iterator::operator++(int) {
  iterator tmp = *this;
  ++index_;
  return tmp;
}

bool logger::iterator::operator==(const iterator& other) const {
  if (labels_ == nullptr && other.labels_ == nullptr) return true;
  if (labels_ == nullptr) return other.index_ >= other.labels_->size();
  if (other.labels_ == nullptr) return index_ >= labels_->size();
  return index_ == other.index_;
}

bool logger::iterator::operator!=(const iterator& other) const {
  return !(*this == other);
}

logger::iterator logger::begin() const {
  auto labels = std::make_shared<std::vector<label_t>>(collect_labels());
  return iterator(this, std::move(labels), 0);
}

logger::iterator logger::end() const {
  return iterator(this, nullptr, 0);
}

logger::iterator logger::begin_with_prefix(const std::string& prefix) const {
  auto all = collect_labels();
  auto labels = std::make_shared<std::vector<label_t>>();
  for (const auto& l : all) {
    if (l.rfind(prefix, 0) == 0) labels->push_back(l);
  }
  return iterator(this, std::move(labels), 0);
}

logger::iterator logger::end_with_prefix(const std::string& prefix) const {
  return end();
}

}  // namespace lablog
