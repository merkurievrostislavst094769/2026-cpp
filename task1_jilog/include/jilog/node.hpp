#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace jilog {

struct position {
  std::size_t line = 1;
  std::size_t column = 1;
};

class error : public std::runtime_error {
 public:
  explicit error(const std::string& msg, position pos = {})
      : std::runtime_error(msg), pos_(pos) {}

  position pos() const noexcept { return pos_; }

 private:
  position pos_;
};

class syntax_error : public error {
 public:
  using error::error;
};

class type_error : public error {
 public:
  using error::error;
};

class node {
 public:
  enum class kind { blank, flag, number, text, list, table };

  node() = default;
  explicit node(bool v) : kind_(kind::flag), value_(v) {}
  explicit node(std::int64_t v)
      : kind_(kind::number), value_(std::variant<std::int64_t, double>(v)) {}
  explicit node(double v)
      : kind_(kind::number), value_(std::variant<std::int64_t, double>(v)) {}
  explicit node(std::string v)
      : kind_(kind::text), value_(std::move(v)) {}
  explicit node(std::vector<node> v)
      : kind_(kind::list), value_(std::move(v)) {}

  node(const node&) = default;
  node& operator=(const node&) = default;
  node(node&& other) noexcept;
  node& operator=(node&& other) noexcept;

  static node make_table(std::vector<std::pair<std::string, node>> entries);

  kind get_kind() const noexcept { return kind_; }

  bool as_flag() const;
  std::int64_t as_int() const;
  double as_double() const;
  const std::string& as_text() const;

  std::size_t size() const;
  const std::vector<std::pair<std::string, node>>& as_table_pairs() const;

  const node& operator[](std::size_t idx) const;
  const node& operator[](const std::string& key) const;

  bool operator==(const node& other) const;
  bool operator!=(const node& other) const { return !(*this == other); }

 private:
  kind kind_ = kind::blank;
  std::variant<std::monostate,
               bool,
               std::variant<std::int64_t, double>,
               std::string,
               std::vector<node>,
               std::vector<std::pair<std::string, node>>>
      value_{};

  std::map<std::string, std::size_t> table_index_;
};

}  // namespace jilog
