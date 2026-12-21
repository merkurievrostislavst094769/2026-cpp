#include "jilog/node.hpp"

#include <utility>

namespace jilog {

namespace {
constexpr const char* kTypeErrorMsg = "jilog: type error";
}

node::node(node&& other) noexcept
    : kind_(other.kind_),
      value_(std::move(other.value_)),
      table_index_(std::move(other.table_index_)) {
  other.kind_ = kind::blank;
  other.value_ = std::monostate{};
  other.table_index_.clear();
}

node& node::operator=(node&& other) noexcept {
  if (this != &other) {
    kind_ = other.kind_;
    value_ = std::move(other.value_);
    table_index_ = std::move(other.table_index_);
    other.kind_ = kind::blank;
    other.value_ = std::monostate{};
    other.table_index_.clear();
  }
  return *this;
}

node node::make_table(std::vector<std::pair<std::string, node>> entries) {
  node n;
  n.kind_ = kind::table;
  n.value_ = std::move(entries);
  auto& vec = std::get<std::vector<std::pair<std::string, node>>>(n.value_);
  for (std::size_t i = 0; i < vec.size(); ++i) {
    n.table_index_.try_emplace(vec[i].first, i);
  }
  return n;
}

bool node::as_flag() const {
  if (kind_ != kind::flag) throw type_error(kTypeErrorMsg);
  return std::get<bool>(value_);
}

std::int64_t node::as_int() const {
  if (kind_ != kind::number) throw type_error(kTypeErrorMsg);
  const auto& v = std::get<std::variant<std::int64_t, double>>(value_);
  if (!std::holds_alternative<std::int64_t>(v)) throw type_error(kTypeErrorMsg);
  return std::get<std::int64_t>(v);
}

double node::as_double() const {
  if (kind_ != kind::number) throw type_error(kTypeErrorMsg);
  const auto& v = std::get<std::variant<std::int64_t, double>>(value_);
  if (std::holds_alternative<double>(v)) return std::get<double>(v);
  return static_cast<double>(std::get<std::int64_t>(v));
}

const std::string& node::as_text() const {
  if (kind_ != kind::text) throw type_error(kTypeErrorMsg);
  return std::get<std::string>(value_);
}

std::size_t node::size() const {
  if (kind_ == kind::list) {
    return std::get<std::vector<node>>(value_).size();
  }
  if (kind_ == kind::table) {
    return std::get<std::vector<std::pair<std::string, node>>>(value_).size();
  }
  throw type_error(kTypeErrorMsg);
}

const std::vector<std::pair<std::string, node>>& node::as_table_pairs() const {
  if (kind_ != kind::table) throw type_error(kTypeErrorMsg);
  return std::get<std::vector<std::pair<std::string, node>>>(value_);
}

const node& node::operator[](std::size_t idx) const {
  if (kind_ != kind::list) throw type_error(kTypeErrorMsg);
  const auto& v = std::get<std::vector<node>>(value_);
  if (idx >= v.size()) throw type_error("jilog: index out of range");
  return v[idx];
}

const node& node::operator[](const std::string& key) const {
  if (kind_ != kind::table) throw type_error(kTypeErrorMsg);
  auto it = table_index_.find(key);
  if (it == table_index_.end()) throw type_error("jilog: key not found");
  const auto& v = std::get<std::vector<std::pair<std::string, node>>>(value_);
  return v[it->second].second;
}

bool node::operator==(const node& other) const {
  return kind_ == other.kind_ && value_ == other.value_;
}

}  // namespace jilog
