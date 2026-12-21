#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

namespace wavebench {

class error : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

class config_error : public error {
 public:
  using error::error;
};

class numerics_error : public error {
 public:
  numerics_error(const std::string& what, std::size_t area, std::size_t step,
                 std::size_t node_i, std::size_t node_j)
      : error(what),
        area_(area),
        step_(step),
        node_i_(node_i),
        node_j_(node_j) {}

  std::size_t area() const noexcept { return area_; }
  std::size_t step() const noexcept { return step_; }
  std::size_t node_i() const noexcept { return node_i_; }
  std::size_t node_j() const noexcept { return node_j_; }

 private:
  std::size_t area_;
  std::size_t step_;
  std::size_t node_i_;
  std::size_t node_j_;
};

}  // namespace wavebench
