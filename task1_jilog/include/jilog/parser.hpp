#pragma once

#include <cstddef>
#include <istream>
#include <string>
#include <string_view>

#include "jilog/lexer.hpp"
#include "jilog/node.hpp"

namespace jilog {

class reader {
 public:
  struct options {
    std::size_t max_depth = 128;  // E = 128 для V = 9
  };

  explicit reader(options opts);
  reader() : reader(options{}) {}

  node parse(std::string_view text);
  node parse_stream(std::istream& in);

 private:
  options opts_;

  node parse_value(lexer& lx, std::size_t depth, token first);
  node parse_list(lexer& lx, std::size_t depth, position open_pos);
  node parse_table(lexer& lx, std::size_t depth, position open_pos);
};

}  // namespace jilog
