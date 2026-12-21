#pragma once

#include <cstddef>
#include <ostream>
#include <string>

#include "jilog/node.hpp"

namespace jilog {

class writer {
 public:
  struct options {
    bool pretty = false;
    std::size_t indent = 2;
  };

  explicit writer(options opts);
  writer() : writer(options{}) {}

  std::string dump(const node& n) const;

 private:
  options opts_;

  void dump_value(const node& n, std::string& out, std::size_t depth) const;
  void dump_list(const node& n, std::string& out, std::size_t depth) const;
  void dump_table(const node& n, std::string& out, std::size_t depth) const;
  void dump_string(const std::string& s, std::string& out) const;
  void dump_number_int(std::int64_t v, std::string& out) const;
  void dump_number_double(double v, std::string& out) const;
};

std::ostream& operator<<(std::ostream& os, const node& n);

}  // namespace jilog
