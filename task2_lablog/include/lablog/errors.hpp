#pragma once

#include <cstddef>
#include <stdexcept>
#include <string>

namespace lablog {

class error : public std::runtime_error {
 public:
  using std::runtime_error::runtime_error;
};

class io_error : public error {
 public:
  io_error(const std::string& what, int errno_code)
      : error(what), errno_code_(errno_code) {}
  int errno_code() const noexcept { return errno_code_; }

 private:
  int errno_code_;
};

class corrupt_error : public error {
 public:
  corrupt_error(const std::string& what, std::size_t offset)
      : error(what), offset_(offset) {}
  std::size_t offset() const noexcept { return offset_; }

 private:
  std::size_t offset_;
};

class unknown_version : public corrupt_error {
 public:
  using corrupt_error::corrupt_error;
};

}  // namespace lablog
